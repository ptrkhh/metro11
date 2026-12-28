#include "panel_place.h"
#include <dwmapi.h>
#include <thread>
#include <utility>
#include "edge_geometry.h"
#include "files.h"
#include "maximizer.h"
#include "pane.h"
#include "windows.h"

namespace {
HMONITOR g_asked = nullptr;
ULONGLONG g_until = 0;
struct {
    HWND window = nullptr;   // null: all are where Windows has them
    RECT home{};
    HMONITOR at = nullptr;
    bool left = false;       // it has lost the foreground: on its way out
} g_away;

// ponytail: if metro11 crashes while a panel is away, that one stays there until the next time it is asked for on the main
// monitor, or Windows starts it anew. Keep the home in a file if that ever happens to anyone.
void Put(HWND w, const RECT& r, UINT flags) {
    if (!SetWindowPos(w, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE | flags))
        Log("panel: Windows refused to move it (error %lu)", GetLastError());   // also from the thread below
}
}   // namespace

void PanelTo(HMONITOR monitor) {
    g_asked = monitor;
    g_until = GetTickCount64() + 3000;
}

void PanelForeground(HWND w) {
    if (!w) return;
    if (g_away.window) g_away.left = w != g_away.window;
    if (!g_asked || (!IsSearchWindow(w) && !IsWindowsPanel(w))) return;   // the charms can still come and go in between
    const HMONITOR to = std::exchange(g_asked, nullptr), from = PanelMonitor(w);
    if (GetTickCount64() > g_until || to == from) return;
    RECT home = g_away.home;   // asked for again, before it was back
    if (w != g_away.window) {
        PutPanelBack();   // another one
        if (!GetWindowRect(w, &home)) return;
    }
    const HMONITOR usual = MonitorFromRect(&home, MONITOR_DEFAULTTONEAREST);
    if (to == usual) {
        Put(w, home, SWP_ASYNCWINDOWPOS);
        g_away = {};
        return;
    }
    MONITORINFO was{sizeof was}, mi{sizeof mi};
    if (!GetMonitorInfoW(usual, &was) || !GetMonitorInfoW(to, &mi)) return;
    g_away = {.window = w, .home = home, .at = to};
    Put(w, OnOtherMonitor(home, was.rcMonitor, mi.rcMonitor), SWP_ASYNCWINDOWPOS);
    Log("panel: %ls goes to the other monitor", ExeName(w).c_str());
}

void PollPanels() {
    if (g_away.window && (!IsWindow(g_away.window) || (g_away.left && !OnScreen(g_away.window)))) PutPanelBack();
}

void PutPanelBack() {
    if (!g_away.window) return;
    // On a thread of its own, and waited for there: once it is hidden, Windows suspends its program, which then ignores an async call.
    std::thread([w = g_away.window, home = g_away.home] { Put(w, home, 0); }).detach();
    g_away = {};
}

HMONITOR PanelMonitor(HWND w) { return w && w == g_away.window ? g_away.at : MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST); }
