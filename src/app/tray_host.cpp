#include "tray_host.h"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include "files.h"
#include "images.h"
#include "taskbar.h"

// Shell_NotifyIcon sends WM_COPYDATA to the first window of class Shell_TrayWnd. Ours lies above Explorer's, as in ManagedShell
// (Apache-2.0). Never visible: it would take the taskbar's clicks.
namespace {
constexpr wchar_t kClass[] = L"Shell_TrayWnd";
constexpr UINT kExplorerMs = 2000;       // Explorer's time to answer a message
constexpr UINT kSilentMs = 100;          // the same, for kExplorerMs after it has let all of that pass
constexpr UINT kWatchMs = 100;
constexpr ULONGLONG kAskMs = 1000;       // from making the window to asking the programs for their icons
constexpr ULONGLONG kDropMs = 2000;      // between two looks for programs that ended without taking their icon away
constexpr ULONGLONG kClickedMs = 5000;   // a program clicked in our box is told our place for so long

// The UI thread's.
HWND g_app = nullptr;
HANDLE g_thread = nullptr;
DWORD g_threadId = 0;

std::atomic<bool> g_on = false;         // set by the UI thread
std::atomic<HWND> g_window = nullptr;   // set by the icons' thread

// The icons' thread's alone, so without a lock. Another program's message can only come in while the thread waits in
// SendMessageTimeoutW, and nothing that changes these does.
TrayIcons g_icons;
std::map<uint32_t, std::wstring> g_programs;   // by window: a program's name, for the log also after its end

// Both threads', and only ever held to copy.
std::mutex g_lock;
std::vector<TrayIcon> g_published;   // g_icons as of its last change
bool g_told = false;                 // kIconsMessage is under way
std::vector<IconPlace> g_places;
std::map<DWORD, ULONGLONG> g_clicked;   // by process: when an icon of it was clicked in our box

HWND ToWindow(uint32_t handle) { return static_cast<HWND>(LongToHandle(LONG(handle))); }

DWORD ProcessOf(uint32_t window) {   // 0: it has gone
    DWORD pid = 0;
    GetWindowThreadProcessId(ToWindow(window), &pid);
    return pid;
}

std::wstring ProgramOf(uint32_t window) {   // its file name. Not maximizer.h's ExeName: that is only for the UI thread
    std::wstring name = L"(unknown)";
    if (const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ProcessOf(window))) {
        wchar_t path[MAX_PATH];
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(process, 0, path, &size)) name = std::filesystem::path(path).filename().wstring();
        CloseHandle(process);
    }
    return name;
}

// After a change: a line in the log for each that came or went, and a copy for the UI thread.
void Publish() {
    const std::vector<TrayIcon>& now = g_icons.All();
    for (const TrayIcon& i : now) {
        if (!g_programs.contains(i.window)) g_programs[i.window] = ProgramOf(i.window);
        if (!FindIcon(g_published, i.window, i.id, i.guid))   // only this thread changes it
            Log("icons: %ls came, version %u, %s", g_programs[i.window].c_str(), i.version, i.Shown() ? "shown" : "not shown");
    }
    for (const TrayIcon& i : g_published)
        if (!FindIcon(now, i.window, i.id, i.guid))
            Log("icons: %ls went, version %u, %s", g_programs[i.window].c_str(), i.version, i.Shown() ? "was shown" : "wasn't shown");
    std::erase_if(g_programs, [&](const auto& p) {
        return std::none_of(now.begin(), now.end(), [&](const TrayIcon& i) { return i.window == p.first; });
    });
    std::vector<TrayIcon> copy = now;
    bool told;
    {
        const std::lock_guard lock(g_lock);
        g_published.swap(copy);
        told = std::exchange(g_told, true);
    }
    if (told || PostMessageW(g_app, kIconsMessage, 0, 0)) return;
    const std::lock_guard lock(g_lock);
    g_told = false;   // the next change tries again
}

std::shared_ptr<const Pixels> Draw(uint32_t icon) {
    Pixels p = IconPixels(static_cast<HICON>(LongToHandle(LONG(icon))));
    return p.Empty() ? nullptr : std::make_shared<const Pixels>(std::move(p));
}

// "Where is my icon": in our box, if the user has just clicked it there or there is no taskbar to be seen. Else Explorer knows.
std::optional<LRESULT> OurPlace(const WhereQuestion& q) {
    RECT px{};
    bool clicked = false;
    {
        const std::lock_guard lock(g_lock);
        const auto place = std::find_if(g_places.begin(), g_places.end(), [&](const IconPlace& p) {
            return q.guid != GUID{} ? p.guid == q.guid : p.window == q.window && p.id == q.id;
        });
        if (place == g_places.end()) return std::nullopt;
        px = place->px;
        const auto click = g_clicked.find(ProcessOf(place->window));
        clicked = click != g_clicked.end() && GetTickCount64() - click->second <= kClickedMs;
    }
    if (!clicked && IsWindowVisible(FindTaskbar())) return std::nullopt;
    return q.rightBottom ? MAKELONG(px.right, px.bottom) : MAKELONG(px.left, px.top);
}

// Explorer's turn. Measured with windows of our own, 2026-12-27:
// - A message that comes in while the thread waits starts that wait's time anew, and Windows drops what comes in some 30 deep,
//   which so many programs could do at once. So nothing comes in while an icon's message waits: the others stand in line.
// - During a hang of Explorer each of them would then wait for all before it. So after a whole kExplorerMs without an answer the
//   next ones are short. 40 programs at once waited 6 s at most; Shell_NotifyIcon gives a hung Explorer 7 s.
// Any other message lets one more in: Explorer may have to send us one before it can answer, and must not wait for us.
LRESULT AskExplorer(HWND explorer, UINT msg, WPARAM wp, LPARAM lp, bool icon) {
    static int nested = 0;
    static ULONGLONG silent = 0;   // when it last let kExplorerMs pass; 0: it has answered since
    const bool brief = GetTickCount64() - silent < kExplorerMs;
    DWORD_PTR answer = 0;
    ++nested;
    const bool ok = SendMessageTimeoutW(explorer, msg, wp, lp, SMTO_ABORTIFHUNG | (icon || nested > 1 ? SMTO_BLOCK : 0u),
                                        brief ? kSilentMs : kExplorerMs, &answer) != 0;
    const DWORD error = GetLastError();
    --nested;
    if (ok) {
        silent = 0;
        return LRESULT(answer);
    }
    if (!silent) Log("icons: Explorer doesn't answer (message %u, error %lu)", msg, error);
    if (!brief) silent = GetTickCount64();
    return 0;
}

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COPYDATA || msg == WM_ACTIVATEAPP || msg == WM_COMMAND || msg >= WM_USER) {
        // Good until this returns, whatever comes in meanwhile. So is the icon's handle in it.
        const auto* data = msg == WM_COPYDATA ? reinterpret_cast<const COPYDATASTRUCT*>(lp) : nullptr;
        if (data && data->dwData == 3)
            if (const auto question = ParseWhere(data->lpData, data->cbData))
                if (const auto place = OurPlace(*question)) return *place;
        const bool icon = data && data->dwData;   // 0: SHAppBarMessage
        LRESULT answer = 0;
        if (const HWND explorer = g_on ? FindTaskbar() : nullptr) answer = AskExplorer(explorer, msg, wp, lp, icon);
        else DestroyWindow(hwnd);   // now, not at the next look: a new Explorer must not find it, and messages come before timers
        if (!data || data->dwData != 1) return answer;
        const unsigned changes = g_icons.Changes();
        const bool taken = g_icons.OnData(data->lpData, data->cbData, answer != 0, Draw);
        if (g_icons.Changes() != changes) Publish();
        return taken;
    }
    if (msg == WM_WINDOWPOSCHANGING) reinterpret_cast<WINDOWPOS*>(lp)->flags &= ~SWP_SHOWWINDOW;   // never visible, whoever asks
    if (msg == WM_NCDESTROY) g_window = nullptr;   // a WM_CLOSE from anyone: Watch makes a new one
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// What Explorer sends to all windows as it starts: programs then add their icons again. Not to our own process: there it means
// that Explorer has restarted.
void AskForIcons() {
    EnumWindows(
        [](HWND w, LPARAM created) -> BOOL {
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            if (pid != GetCurrentProcessId()) SendNotifyMessageW(w, UINT(created), 0, 0);
            return TRUE;
        },
        LPARAM(RegisterWindowMessageW(L"TaskbarCreated")));
    Log("icons: asked the programs for theirs");
}

// The window is there while Explorer's taskbar is, no longer: an Explorer that starts and finds it may take itself for a second
// one and not become the desktop. It is the first of its class, at the taskbar's place: some programs put a window beside it.
void Watch() {
    static ULONGLONG made = 0, dropped = 0;
    static bool asked = false, failed = false;
    const ULONGLONG now = GetTickCount64();
    if (now - dropped >= kDropMs) {
        dropped = now;
        if (g_icons.Drop([](uint32_t w) { return IsWindow(ToWindow(w)) != FALSE; })) Publish();
    }
    HWND window = g_window;
    const HWND explorer = FindTaskbar();
    if (!explorer) {
        if (window) DestroyWindow(window);
        return;
    }
    RECT at{}, mine{};
    GetWindowRect(explorer, &at);
    if (!window) {
        window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass, kIconsWindowName, WS_POPUP, at.left,
                                 at.top, at.right - at.left, at.bottom - at.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window) {
            if (!std::exchange(failed, true)) Log("icons: can't make the window (error %lu)", GetLastError());
            return;
        }
        ChangeWindowMessageFilterEx(window, WM_COPYDATA, MSGFLT_ALLOW, nullptr);   // from sandboxed programs too
        g_window = window;
        made = now;
        asked = failed = false;
        Log("icons: the window is there");
    }
    GetWindowRect(window, &mine);
    const bool first = FindWindowW(kClass, nullptr) == window;
    if (!first || !EqualRect(&at, &mine))
        SetWindowPos(window, HWND_TOPMOST, at.left, at.top, at.right - at.left, at.bottom - at.top,
                     SWP_NOACTIVATE | (first ? SWP_NOZORDER : 0u));
    if (!asked && now - made >= kAskMs) {
        asked = true;
        AskForIcons();
    }
}

DWORD WINAPI Run(LPVOID) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = Proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClass;
    RegisterClassW(&wc);   // fails the second time: it is there
    const UINT_PTR timer = SetTimer(nullptr, 0, kWatchMs, nullptr);
    MSG msg;
    // Some tools end Explorer with a WM_QUIT to the taskbar's window, which is ours: only one without a window is StopTrayHost's.
    while (GetMessageW(&msg, nullptr, 0, 0) > 0 || msg.hwnd) {
        if (msg.message == WM_TIMER && !msg.hwnd) Watch();
        else DispatchMessageW(&msg);
    }
    KillTimer(nullptr, timer);
    if (g_window) DestroyWindow(g_window);
    g_icons = {};   // what changes from now on isn't seen
    g_programs.clear();
    const std::lock_guard lock(g_lock);
    g_published.clear();
    g_told = false;
    return 0;
}
}   // namespace

void StartTrayHost(HWND app) {
    if (g_thread) return;
    g_app = app;
    g_on = true;
    g_thread = CreateThread(nullptr, 0, Run, nullptr, 0, &g_threadId);
}

void StopTrayHost() {
    if (!g_thread) return;
    g_on = false;   // from now on the thread waits for Explorer no more
    // Fails until the thread has a message queue; it makes one at its first GetMessage.
    while (!PostThreadMessageW(g_threadId, WM_QUIT, 0, 0) && WaitForSingleObject(g_thread, 10) == WAIT_TIMEOUT) {}
    // The window goes at once, and with it whatever else would come in. Only what is under way still takes its time: a message
    // that waits for a hung Explorer, and one that came in meanwhile, kExplorerMs each.
    if (const HWND w = g_window) SendNotifyMessageW(w, WM_CLOSE, 0, 0);
    WaitForSingleObject(g_thread, INFINITE);
    CloseHandle(g_thread);
    g_thread = nullptr;
}

std::vector<TrayIcon> IconsNow() {
    std::vector<TrayIcon> icons;
    {
        const std::lock_guard lock(g_lock);
        g_told = false;
        icons = g_published;
    }
    std::erase_if(icons, [](const TrayIcon& i) { return !i.Shown() || ProcessOf(i.window) == GetCurrentProcessId(); });
    return icons;
}

void SetIconPlaces(std::vector<IconPlace> places) {
    const std::lock_guard lock(g_lock);
    g_places.swap(places);
}

bool ClickIcon(const TrayIcon& icon, IconClick click, POINT at) {
    const HWND window = ToWindow(icon.window);
    const DWORD pid = ProcessOf(icon.window);
    bool sent = pid && IsWindow(window);
    if (sent) {
        AllowSetForegroundWindow(pid);
        {
            const ULONGLONG now = GetTickCount64();
            const std::lock_guard lock(g_lock);
            std::erase_if(g_clicked, [now](const auto& c) { return now - c.second > kClickedMs; });
            g_clicked[pid] = now;
        }
        SetCursorPos(at.x, at.y);   // older programs open their menu at the cursor, which a finger doesn't move
        for (const auto& [wp, lp] : ClickMessages(icon, click, at)) sent = PostMessageW(window, icon.callback, wp, lp) && sent;
    }
    Log("icons: %s on %ls (version %u): %s", click == IconClick::Menu ? "menu" : click == IconClick::Tap ? "tap" : "double tap",
        ProgramOf(icon.window).c_str(), icon.version, sent ? "sent" : pid ? "refused" : "it has gone");
    return sent;
}
