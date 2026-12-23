#include "maximizer.h"
#include <windows.h>
#include <dwmapi.h>
#include <algorithm>
#include <filesystem>
#include <unordered_map>
#include "files.h"
#include "same_text.h"
#include "window_rules.h"

namespace {
std::vector<HWINEVENTHOOK> g_hooks;
std::vector<std::wstring> g_exclusions;
std::unordered_map<HWND, std::wstring> g_exeNames;   // per window: a window's process doesn't change
FightGuard g_guard;
std::unordered_map<HWND, uint64_t> g_lastAttempt;   // per window: when we last tried to maximize it
HWND g_moving = nullptr;   // the window in a move or resize, if any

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
    f.maximized = IsZoomed(w) != FALSE;
    f.arranged = IsWindowArranged(w) != FALSE;
    MONITORINFO mi{sizeof mi};
    RECT r{};
    f.coversMonitor = GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi) && GetWindowRect(w, &r) &&
                      r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right &&
                      r.bottom >= mi.rcMonitor.bottom;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    f.ours = pid == GetCurrentProcessId();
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

void MaybeMaximize(HWND w) {
    WindowFacts f = Facts(w);
    if (!NeedsMaximize(f, {})) return;   // the cheap checks first: the exe name needs a process handle
    f.exe = ExeName(w);
    if (!NeedsMaximize(f, g_exclusions)) return;
    // Our maximize lands asynchronously: events within 1 s of an attempt are its echo, not the app fighting back.
    const uint64_t now = GetTickCount64();
    if (const auto it = g_lastAttempt.find(w); it != g_lastAttempt.end() && now - it->second < 1000) return;
    if (!g_guard.Allow(uintptr_t(w), now)) return;
    g_lastAttempt[w] = now;
    Log("maximize: %ls (%ls)", f.exe.c_str(), f.className.c_str());
    ShowWindowAsync(w, SW_MAXIMIZE);   // async, so a hung app can't block us; maximizes on the window's monitor
}

void CALLBACK OnEvent(HWINEVENTHOOK, DWORD event, HWND w, LONG object, LONG child, DWORD, DWORD) {
    if (!w || object != OBJID_WINDOW || child != CHILDID_SELF) return;
    if (event == EVENT_OBJECT_DESTROY) {   // before the root check: the window is already gone, so it has no root
        g_guard.Forget(uintptr_t(w));
        g_exeNames.erase(w);
        g_lastAttempt.erase(w);
        if (g_moving == w) g_moving = nullptr;
        return;
    }
    if (GetAncestor(w, GA_ROOT) != w) return;
    switch (event) {
    case EVENT_SYSTEM_MOVESIZESTART:
        g_moving = w;
        return;
    case EVENT_SYSTEM_MOVESIZEEND:   // a move or resize that didn't end in a snap ends maximized
        g_moving = nullptr;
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
        g_hooks.push_back(
            SetWinEventHook(first, last, nullptr, OnEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS));
    };
    hook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND);
    hook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND);
    hook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_SHOW);
    hook(EVENT_OBJECT_UNCLOAKED, EVENT_OBJECT_UNCLOAKED);
    hook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE);
    EnumWindows([](HWND w, LPARAM) -> BOOL { MaybeMaximize(w); return TRUE; }, 0);
}

bool FillsScreen(HWND w) {
    const WindowFacts f = Facts(w);
    if (f.maximized || f.arranged || f.coversMonitor) return true;
    return std::any_of(g_exclusions.begin(), g_exclusions.end(),
                       [exe = ExeName(w)](const std::wstring& e) { return SameText(e, exe); });
}

void StopMaximizer() {
    for (const HWINEVENTHOOK h : g_hooks) UnhookWinEvent(h);
    g_hooks.clear();
    g_exeNames.clear();
    g_lastAttempt.clear();
    g_guard = FightGuard{};
    g_moving = nullptr;
}
