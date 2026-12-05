#include "maximizer.h"
#include <windows.h>
#include <dwmapi.h>
#include <filesystem>
#include <unordered_map>
#include "files.h"
#include "window_rules.h"

namespace {
std::vector<HWINEVENTHOOK> g_hooks;
std::vector<std::wstring> g_exclusions;
std::unordered_map<HWND, std::wstring> g_exeNames;   // per window: a window's process doesn't change
FightGuard g_guard;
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
    return f;
}

void MaybeMaximize(HWND w) {
    WindowFacts f = Facts(w);
    if (!NeedsMaximize(f, {})) return;   // the cheap checks first: the exe name needs a process handle
    f.exe = ExeName(w);
    if (!NeedsMaximize(f, g_exclusions) || !g_guard.Allow(uintptr_t(w), GetTickCount64())) return;
    Log("maximize: %ls (%ls)", f.exe.c_str(), f.className.c_str());
    ShowWindowAsync(w, SW_MAXIMIZE);   // async, so a hung app can't block us; maximizes on the window's monitor
}

void CALLBACK OnEvent(HWINEVENTHOOK, DWORD event, HWND w, LONG object, LONG child, DWORD, DWORD) {
    if (!w || object != OBJID_WINDOW || child != CHILDID_SELF || GetAncestor(w, GA_ROOT) != w) return;
    switch (event) {
    case EVENT_SYSTEM_MOVESIZESTART:
        g_moving = w;
        return;
    case EVENT_SYSTEM_MOVESIZEEND:   // a move or resize that didn't end in a snap ends maximized
        g_moving = nullptr;
        break;
    case EVENT_OBJECT_DESTROY:
        g_guard.Forget(uintptr_t(w));
        g_exeNames.erase(w);
        return;
    case EVENT_OBJECT_SHOW:             // a window appears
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
    hook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE);
    EnumWindows([](HWND w, LPARAM) -> BOOL { MaybeMaximize(w); return TRUE; }, 0);
}

void StopMaximizer() {
    for (const HWINEVENTHOOK h : g_hooks) UnhookWinEvent(h);
    g_hooks.clear();
    g_exeNames.clear();
    g_guard = FightGuard{};
    g_moving = nullptr;
}
