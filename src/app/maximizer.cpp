#include "maximizer.h"
#include <windows.h>
#include <dwmapi.h>
#include <filesystem>
#include <format>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "card.h"
#include "files.h"
#include "snap.h"
#include "start.h"
#include "ui.h"
#include "window_rules.h"

namespace {
std::vector<HWINEVENTHOOK> g_hooks;
std::vector<std::wstring> g_exclusions;
std::unordered_map<HWND, std::wstring> g_exeNames;   // per window: a window's process doesn't change
FightGuard g_guard;
HWND g_moving = nullptr;   // the window in a move or resize, if any
std::unordered_set<HWND> g_full;    // the windows that were maximized or snapped when last seen; a move that begins may have undone it already
std::unordered_set<HWND> g_later;   // the windows to look at again
UINT_PTR g_timer = 0;               // runs only while there are any

WindowFacts Facts(HWND w) {
    const LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE), ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    WindowFacts f;
    f.visible = IsWindowVisible(w) != FALSE;
    BOOL cloaked = FALSE;
    f.cloaked = SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked;
    f.child = (style & WS_CHILD) != 0;
    f.owned = GetWindow(w, GW_OWNER) != nullptr;
    f.toolWindow = (ex & WS_EX_TOOLWINDOW) != 0;
    f.sizable = (style & WS_THICKFRAME) != 0;
    f.maximizeBox = (style & WS_MAXIMIZEBOX) != 0;
    f.minimized = IsIconic(w) != FALSE;
    f.arranged = IsWindowArranged(w) != FALSE;
    MONITORINFO mi{sizeof mi};
    RECT r{};
    const bool placed = GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi) && GetWindowRect(w, &r);
    if (IsZoomed(w)) {
        f.maximized = !placed || IsFullSize(r, mi.rcWork);
        if (!f.maximized) f.shrunk = {r.right - r.left, r.bottom - r.top};
    }
    f.coversMonitor = placed && r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top &&
                      r.right >= mi.rcMonitor.right && r.bottom >= mi.rcMonitor.bottom;
    f.ours = ui::IsOurs(w);   // not our file dialogs: they are maximized like any app's
    wchar_t className[256] = L"";
    GetClassNameW(w, className, 256);
    f.className = className;
    if (f.className == L"#32770") {   // a dialog: is it the shell's file or folder picker?
        bool found = false;
        EnumChildWindows(
            w,
            [](HWND child, LPARAM out) -> BOOL {
                wchar_t name[32] = L"";
                GetClassNameW(child, name, 32);
                if (wcscmp(name, L"SHELLDLL_DefView") != 0) return TRUE;
                *reinterpret_cast<bool*>(out) = true;
                return FALSE;   // found: stop
            },
            reinterpret_cast<LPARAM>(&found));
        f.fileDialog = found;
    }
    return f;
}

void LookLater(HWND w);

// Takes away the maximized style that keeps a shrunk window from being maximized. Async, as below.
void Unmaximize(HWND w) {
    WINDOWPLACEMENT p{sizeof p};
    MONITORINFO mi{sizeof mi};
    RECT r{};
    if (!GetWindowPlacement(w, &p) || !GetWindowRect(w, &r) ||
        !GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi))
        return;
    // Its app put it here, and not Windows, which maximizes to the top left corner: then this is its normal place too, so that
    // it is maximized on this monitor. The old one may be on another.
    if (r.left > mi.rcWork.left || r.top > mi.rcWork.top) {
        p.rcNormalPosition = r;
        // In "workspace coordinates": without what a bar at the left or the top takes from the monitor.
        OffsetRect(&p.rcNormalPosition, mi.rcMonitor.left - mi.rcWork.left, mi.rcMonitor.top - mi.rcWork.top);
    }
    p.flags = WPF_ASYNCWINDOWPLACEMENT;
    p.showCmd = SW_SHOWNOACTIVATE;
    p.ptMaxPosition = {-1, -1};   // Windows' own choice, not where it is now
    SetWindowPlacement(w, &p);
}

void MaybeMaximize(HWND w, bool later = false) {
    WindowFacts f = Facts(w);
    if (f.maximized) g_guard.Full(uintptr_t(w));
    if (f.maximized || f.arranged) g_full.insert(w);
    else g_full.erase(w);
    if (!NeedsMaximize(f, {})) return;   // the cheap checks first: the exe name needs a process handle
    if (Snapping(w)) return LookLater(w);   // on its way to a half it can be neither maximized nor snapped for a moment
    f.exe = ExeName(w);
    if (!NeedsMaximize(f, g_exclusions)) return;
    if (g_guard.GaveUp(uintptr_t(w), f.shrunk)) return;
    if ((later || f.shrunk.cx) && StartOpen()) return LookLater(w);   // once it has closed: this may take the foreground from it
    const MaximizeStep step = g_guard.Look(uintptr_t(w), GetTickCount64(), f.shrunk);
    if (step == MaximizeStep::LookLater) return LookLater(w);
    if (step == MaximizeStep::Leave) return;
    const bool giveUp = step == MaximizeStep::GiveUp;
    const std::wstring made = f.shrunk.cx ? std::format(L", made {}x{} by its app", f.shrunk.cx, f.shrunk.cy) : L"";
    Log("maximize: %ls%ls (%ls)%ls", giveUp ? L"gave up on " : L"", f.exe.c_str(), f.className.c_str(), made.c_str());
    if (giveUp) return;
    if (f.shrunk.cx) Unmaximize(w);
    ShowWindowAsync(w, SW_MAXIMIZE);   // async, so a hung app can't block us; maximizes on the window's monitor
}

void CALLBACK OnTimer(HWND, UINT, UINT_PTR, DWORD) {
    for (const HWND w : std::exchange(g_later, {}))
        if (w != g_moving) MaybeMaximize(w, true);   // back into g_later if it is still too early; the end of a move looks itself
    if (!g_later.empty()) return;
    KillTimer(nullptr, g_timer);
    g_timer = 0;
}

void LookLater(HWND w) {
    g_later.insert(w);
    if (!g_timer) g_timer = SetTimer(nullptr, 0, 250, OnTimer);
}

void CALLBACK OnEvent(HWINEVENTHOOK, DWORD event, HWND w, LONG object, LONG child, DWORD, DWORD) {
    if (!w || object != OBJID_WINDOW || child != CHILDID_SELF) return;
    if (event == EVENT_OBJECT_DESTROY) {   // before the root check: the window is already gone, so it has no root
        g_guard.Forget(uintptr_t(w));
        g_exeNames.erase(w);
        g_later.erase(w);
        g_full.erase(w);
        if (g_moving == w) g_moving = nullptr;
        return;
    }
    if (GetAncestor(w, GA_ROOT) != w) return;
    switch (event) {
    case EVENT_SYSTEM_MOVESIZESTART: {
        g_moving = w;
        WindowFacts f = Facts(w);
        f.exe = ExeName(w);
        // Not a tab that is dragged out of a browser's window: it has a window of its own by then, and may go into another one.
        if (g_full.contains(w) && IsManaged(f, g_exclusions) && !g_guard.GaveUp(uintptr_t(w), f.shrunk)) TitleDrag(w);
        return;
    }
    case EVENT_SYSTEM_MOVESIZEEND:   // a move or resize that didn't end in a snap ends maximized
        g_moving = nullptr;
        // It was the user, not the app that fights: three quick drags are no reason to give up. {1, 1}: nor to begin again.
        if (!g_guard.GaveUp(uintptr_t(w), {1, 1})) g_guard.Forget(uintptr_t(w));
        break;
    case EVENT_OBJECT_SHOW:             // a window appears
    case EVENT_OBJECT_UNCLOAKED:        // a Store app or a window on another desktop becomes visible
    case EVENT_SYSTEM_MINIMIZEEND:      // restored from the taskbar
    case EVENT_OBJECT_LOCATIONCHANGE:   // restored down, or resized by its app
        if (w == g_moving) return;
        break;
    default:
        return;
    }
    MaybeMaximize(w);
}
}   // namespace

void StartMaximizer(const std::vector<std::wstring>& exclusions) {
    if (!g_hooks.empty()) return;
    g_exclusions = exclusions;
    const auto hook = [](DWORD first, DWORD last) {
        g_hooks.push_back(SetWinEventHook(first, last, nullptr, OnEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNTHREAD));
    };
    hook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND);
    hook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND);
    hook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_SHOW);
    hook(EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_UNCLOAKED);
    hook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE);
    EnumWindows([](HWND w, LPARAM) -> BOOL { MaybeMaximize(w); return TRUE; }, 0);
}

std::wstring ExeName(HWND w) {
    if (const auto it = g_exeNames.find(w); it != g_exeNames.end()) return it->second;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    std::wstring name;
    if (const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t path[MAX_PATH];
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(process, 0, path, &size)) name = std::filesystem::path(path).filename().wstring();
        CloseHandle(process);
    }
    return g_exeNames[w] = name;
}

bool FillsScreen(HWND w) {
    WindowFacts f = Facts(w);
    f.exe = ExeName(w);
    return f.maximized || f.arranged || f.coversMonitor || g_guard.GaveUp(uintptr_t(w), f.shrunk) ||
           IsExcluded(f.exe, g_exclusions) || (f.shrunk.cx && !IsManaged(f, g_exclusions));   // shrunk, and not ours to maximize
}

bool IsLeftAlone(HWND w) { return IsExcluded(ExeName(w), g_exclusions); }

bool WillMaximize(HWND w) {
    WindowFacts f = Facts(w);
    if (!NeedsMaximize(f, {})) return false;   // the cheap checks first
    f.exe = ExeName(w);
    return NeedsMaximize(f, g_exclusions) && !g_guard.GaveUp(uintptr_t(w), f.shrunk);
}

bool MaximizeAnyway(HWND w) {
    WindowFacts f = Facts(w);
    f.exe = ExeName(w);
    return IsManaged(f, g_exclusions) && !f.coversMonitor && !g_guard.GaveUp(uintptr_t(w), f.shrunk) && ShowWindowAsync(w, SW_MAXIMIZE);
}

void StopMaximizer() {
    for (const HWINEVENTHOOK h : g_hooks) UnhookWinEvent(h);
    g_hooks.clear();
    g_exeNames.clear();
    g_later.clear();
    g_full.clear();
    if (g_timer) KillTimer(nullptr, g_timer);
    g_timer = 0;
    g_guard = FightGuard{};
    g_moving = nullptr;
}
