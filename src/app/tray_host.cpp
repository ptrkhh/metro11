#include "tray_host.h"
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include "files.h"
#include "icon_asking.h"
#include "images.h"
#include "taskbar.h"

// Shell_NotifyIcon sends WM_COPYDATA to the first window of class Shell_TrayWnd. Ours lies above Explorer's, as in ManagedShell
// (Apache-2.0). Never visible: it would take the taskbar's clicks.
namespace {
constexpr wchar_t kClass[] = L"Shell_TrayWnd";
constexpr UINT kExplorerMs = 2000;       // Explorer's time to answer a message
constexpr UINT kSilentMs = 50;           // the same, for kExplorerMs after it has let all of that pass, and while we stop
constexpr UINT kWatchMs = 100;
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
IconAsking g_asking;       // when to ask the programs for their icons
HWND g_seen = nullptr;     // the Explorer window that is about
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

// Lines that could come all day: some programs add and remove their icon again and again, and an Explorer may never answer.
struct FewLines {
    const char* about;
    int left;   // in this run of metro11
    template <class... A> void operator()(const char* format, A... a) {
        if (left <= 0) return;
        Log(format, a...);
        if (--left == 0) Log("icons: no more lines about %s", about);
    }
};
FewLines g_logChange{"icons that come and go", 500}, g_logAsking{"asking Explorer and the programs", 100};

// After a change: a line in the log for each that came or went, and a copy for the UI thread.
void Publish() {
    const auto say = [](const TrayIcon& i, const char* what) {
        g_logChange("icons: %ls %s, version %u, %s", g_programs[i.window].c_str(), what, i.version, i.Shown() ? "shown" : "not shown");
    };
    const std::vector<TrayIcon>& now = g_icons.All();
    for (const TrayIcon& i : now) {
        if (!g_programs.contains(i.window)) g_programs[i.window] = ProgramOf(i.window);
        if (!FindIcon(g_published, i.window, i.id, i.guid)) say(i, "came");   // only this thread changes g_published
    }
    for (const TrayIcon& i : g_published)
        if (!FindIcon(now, i.window, i.id, i.guid)) say(i, "went");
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

// "Where is my icon": in our box, if the user has just clicked it there or the taskbar is hidden. Else Explorer knows.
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
    if (!clicked && !TaskbarHidden()) return std::nullopt;
    return q.rightBottom ? MAKELONG(px.right, px.bottom) : MAKELONG(px.left, px.top);
}

// Explorer's turn. None: it didn't answer. Measured with windows of our own, 2026-12-27:
// - A message that comes in while the thread waits starts that wait's time anew, and Windows drops what comes in some 30 deep,
//   which so many programs could do at once. So nothing comes in while an icon's message waits: the others stand in line.
// - During a hang of Explorer each of them would then wait for all before it. So after a whole kExplorerMs without an answer the
//   next ones are short. 40 programs at once waited 6.3 s at most, 60 of them 7.5 s; Shell_NotifyIcon itself gives a hung
//   Explorer 7 s, or as long as Windows doesn't notice the hang. What is lost by it is asked for again: g_asking.
// Any other message lets one more in: Explorer may have to send us one before it can answer, and must not wait for us.
std::optional<LRESULT> AskExplorer(HWND explorer, UINT msg, WPARAM wp, LPARAM lp, bool icon) {
    static HWND asked = nullptr;   // the rest is about this one
    static ULONGLONG silent = 0;   // when it last let a whole kExplorerMs pass; 0: it has answered since, more than a WM_NULL
    static bool said = false;
    static int nested = 0;
    if (std::exchange(asked, explorer) != explorer) {
        silent = 0;
        said = false;
    }
    const ULONGLONG start = GetTickCount64();
    const bool brief = !g_on || (silent && start - silent < kExplorerMs);
    DWORD_PTR answer = 0;
    ++nested;
    // ERRORONEXIT: else an Explorer that ends meanwhile counts as an answer.
    const UINT flags = SMTO_ABORTIFHUNG | SMTO_ERRORONEXIT | (icon || nested > 1 ? SMTO_BLOCK : 0u);
    const bool ok = SendMessageTimeoutW(explorer, msg, wp, lp, flags, brief ? kSilentMs : kExplorerMs, &answer) != 0;
    const DWORD error = GetLastError();
    --nested;
    if (ok) {
        if (msg != WM_NULL) {
            silent = 0;
            said = false;
        }
        return LRESULT(answer);
    }
    if (!std::exchange(said, true)) g_logAsking("icons: Explorer doesn't answer (message %u, error %lu)", msg, error);
    if (!brief && GetTickCount64() - start >= kExplorerMs - 50) silent = GetTickCount64();   // 50: the clock goes in steps of 16
    return std::nullopt;
}

UINT TaskbarCreated() {   // what Explorer sends to all windows as it starts: programs then add their icons again
    static const UINT message = RegisterWindowMessageW(L"TaskbarCreated");
    return message;
}

LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == TaskbarCreated()) return 0;   // Explorer's own: not back to it
    if (msg == WM_COPYDATA || msg == WM_ACTIVATEAPP || msg == WM_COMMAND || msg >= WM_USER) {
        // Good until this returns, whatever comes in meanwhile. So is the icon's handle in it.
        const auto* data = msg == WM_COPYDATA ? reinterpret_cast<const COPYDATASTRUCT*>(lp) : nullptr;
        if (data && data->dwData == 3)
            if (const auto question = ParseWhere(data->lpData, data->cbData))
                if (const auto place = OurPlace(*question)) return *place;
        const bool icon = data && data->dwData;   // 0: SHAppBarMessage
        std::optional<LRESULT> answer;
        if (const HWND explorer = FindTaskbar()) answer = AskExplorer(explorer, msg, wp, lp, icon);
        else DestroyWindow(hwnd);   // now, not at the next look: a new Explorer must not find it, and messages come before timers
        if (!data || data->dwData != 1) return answer.value_or(0);
        // ponytail: a NIM_MODIFY or NIM_DELETE that Explorer missed isn't made up for in its own list: Windows' taskbar shows an
        // old picture until that program's next change. We would have to send it ourselves, from our list.
        if (!answer) g_asking.Missed(GetTickCount64());
        const unsigned changes = g_icons.Changes();
        const bool taken = g_icons.OnData(data->lpData, data->cbData, answer ? std::optional(*answer != 0) : std::nullopt, Draw);
        if (g_icons.Changes() != changes) Publish();
        return taken;
    }
    if (msg == WM_WINDOWPOSCHANGING) reinterpret_cast<WINDOWPOS*>(lp)->flags &= ~SWP_SHOWWINDOW;   // never visible, whoever asks
    if (msg == WM_NCDESTROY) g_window = nullptr;   // a WM_CLOSE from anyone: Watch makes a new one
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// As Explorer does. Not to our own process: there it means that Explorer has restarted. The app's window hears of it by our message.
void AskForIcons() {
    g_asking.Asked();
    EnumWindows(
        [](HWND w, LPARAM) -> BOOL {
            DWORD pid = 0;
            GetWindowThreadProcessId(w, &pid);
            if (pid != GetCurrentProcessId()) SendNotifyMessageW(w, TaskbarCreated(), 0, 0);
            return TRUE;
        },
        0);
    PostMessageW(g_app, kIconsMessage, 1, 0);
    g_logAsking("icons: asked the programs for theirs");
}

// The window is there while Explorer's taskbar is, no longer: an Explorer that starts and finds it may take itself for a second
// one and not become the desktop. It is the first of its class, at the taskbar's place: some programs put a window beside it.
void Watch() {
    static ULONGLONG dropped = 0;
    static bool failed = false;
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
    if (std::exchange(g_seen, explorer) != explorer) g_asking.NewExplorer(now);
    else if (!window) g_asking.Missed(now, false);   // someone closed ours: what came since went past it
    if (!window) {
        window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass, kIconsWindowName, WS_POPUP, at.left,
                                 at.top, at.right - at.left, at.bottom - at.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!window) {
            if (!std::exchange(failed, true)) Log("icons: can't make the window (error %lu)", GetLastError());
            return;
        }
        ChangeWindowMessageFilterEx(window, WM_COPYDATA, MSGFLT_ALLOW, nullptr);   // from sandboxed programs too
        g_window = window;
        failed = false;
        Log("icons: the window is there");
    }
    GetWindowRect(window, &mine);
    const bool first = FindWindowW(kClass, nullptr) == window;
    if (!first || !EqualRect(&at, &mine))
        SetWindowPos(window, HWND_TOPMOST, at.left, at.top, at.right - at.left, at.bottom - at.top,
                     SWP_NOACTIVATE | (first ? SWP_NOZORDER : 0u));
    // Under a panel of Windows' own, such as Quick Settings or the tray's menu, Explorer's lies above all normal windows, hidden or
    // not (measured 2026-12-27). What the programs send meanwhile goes past us, so nor is this the time to ask them.
    // ponytail: an icon that a program takes away meanwhile stays in our list until the program's window goes.
    if (!first && FindWindowW(kClass, nullptr) == explorer) g_asking.Missed(now, false);
    if (!g_asking.Due(now)) return;
    if (AskExplorer(explorer, WM_NULL, 0, 0, true)) AskForIcons();   // it can take them now
    else g_asking.Later(GetTickCount64());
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
    if (g_asking.Missing()) AskForIcons();   // from now on they go straight to Explorer
    g_asking = {};
    g_seen = nullptr;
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
    g_on = false;   // from now on Explorer gets kSilentMs for each message
    // Fails until the thread has a message queue; it makes one at its first GetMessage.
    while (!PostThreadMessageW(g_threadId, WM_QUIT, 0, 0) && WaitForSingleObject(g_thread, 10) == WAIT_TIMEOUT) {}
    // The window goes after what has come in by now. While Explorer hangs that takes its time: a message that waits, and one that
    // came in meanwhile, kExplorerMs each; those in line, kSilentMs each.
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
    std::string front;
    if (sent) {
        front = AllowSetForegroundWindow(pid) ? ", it may come forward" : std::format(", it may not come forward (error {})", GetLastError());
        {
            const ULONGLONG now = GetTickCount64();
            const std::lock_guard lock(g_lock);
            std::erase_if(g_clicked, [now](const auto& c) { return now - c.second > kClickedMs; });
            g_clicked[pid] = now;
        }
        SetCursorPos(at.x, at.y);   // older programs open their menu at the cursor, which a finger doesn't move
        for (const auto& [wp, lp] : ClickMessages(icon, click, at)) sent = PostMessageW(window, icon.callback, wp, lp) && sent;
    }
    Log("icons: %s on %ls (version %u): %s%s", click == IconClick::Menu ? "menu" : click == IconClick::Tap ? "tap" : "double tap",
        ProgramOf(icon.window).c_str(), icon.version, sent ? "sent" : pid ? "refused" : "it has gone", front.c_str());
    return sent;
}
