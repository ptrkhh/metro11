#include "corners.h"
#include <shellscalingapi.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include "charms.h"
#include "edge_geometry.h"
#include "edges.h"
#include "hot_corner.h"
#include "keys.h"
#include "look.h"
#include "menu.h"
#include "start_corner.h"
#include "start_tip.h"
#include "switcher.h"
#include "ui.h"

namespace {
std::atomic<float> g_size = kCornerDip;   // the mouse hook's thread reads it too
HotCorner g_corner, g_left;   // the right ones; the top-left one
float g_cornerScale = 0;   // the size it was made for: its column is the bar's width in Windows' DIPs
std::atomic<float> g_column = 0;   // the left one's, in Windows' DIPs from the left edge: further out, the hint or the strip goes
HMONITOR g_monitor = nullptr, g_leftMonitor = nullptr;   // where the cursor was last; ... and g_left saw it
bool g_afterMenu = false;   // the strip has had its menu open, or a picture dragged out, and the cursor hasn't been back on the strip since
StartCorner g_tip;
LONG g_tipPx = 0;   // the side of the tip's window, from its last showing

// Between two monitors Windows stops the cursor only in a corner's last 6 px (measured on Windows 11): hard to hit. This does the
// same for all of its size, and while the cursor slides on from there along the side edge. Not in a drag, which is on its way to
// the other monitor, nor for what isn't a mouse's or touchpad's own move: a touch, a pen or a program can put the cursor anywhere.
LRESULT CALLBACK StopInCorner(int code, WPARAM wp, LPARAM lp) {
    static EdgeSlide slide;
    constexpr ULONG_PTR kPenOrTouch = 0xFF515700, kItsMask = 0xFFFFFF00;   // in dwExtraInfo, as Windows documents
    const auto* e = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp);
    POINT from;
    if (code == HC_ACTION && wp == WM_MOUSEMOVE && !(e->flags & LLMHF_INJECTED) && (e->dwExtraInfo & kItsMask) != kPenOrTouch && GetCursorPos(&from)) {
        const HMONITOR m = MonitorFromPoint(from, MONITOR_DEFAULTTONEAREST), next = MonitorFromPoint(e->pt, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{sizeof mi};
        UINT dpiX = 96, dpiY = 96;
        POINT to = e->pt;
        if (!ui::MouseButtonHeld() && GetMonitorInfoW(m, &mi) && SUCCEEDED(GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) {
            const auto px = [&](float dip) { return std::lround(dip * float(dpiX) / 96.0f); };
            const bool holds = slide.Holds(mi.rcMonitor, px(g_size), px(g_column), px(100), from, to);
            if (next != m && (holds || StopsInCorner(mi.rcMonitor, px(g_size), to))) {
                SetCursorPos(to.x, to.y);
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

// The cursor's monitor. Sliding on from a corner between two monitors, a pen soon slips over the edge, which only holds a mouse or
// touchpad: up to 24 DIP beyond still counts as on it.
HMONITOR MonitorAt(POINT& c) {
    const HMONITOR m = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
    const HMONITOR from = g_left.Active() ? g_leftMonitor : g_corner.Active() ? g_monitor : nullptr;
    MONITORINFO mi{sizeof mi};
    UINT dpiX = 96, dpiY = 96;
    if (!from || from == m || !GetMonitorInfoW(from, &mi) || FAILED(GetDpiForMonitor(from, MDT_EFFECTIVE_DPI, &dpiX, &dpiY)) ||
        StripShouldReturn(mi.rcMonitor, dpiX, 24, c))
        return m;
    c = {std::clamp(c.x, mi.rcMonitor.left, mi.rcMonitor.right - 1), std::clamp(c.y, mi.rcMonitor.top, mi.rcMonitor.bottom - 1)};
    return from;
}

// The window used before; sliding down from there, the switcher's strip, which goes when the cursor leaves it.
void PollSwitcherCorner(POINT c, HMONITOR m, const RECT& r, float scale, bool held) {
    // The strip stays with its menu, and while something is dragged out of it, wherever the cursor is. That is beside the strip,
    // so after it too, until the cursor has been back: several apps can be closed in a row, and Esc ends a drag anywhere.
    if (RECT strip{}; g_afterMenu && !MenuOpen() && !SwitcherDragging() && GetWindowRect(SwitcherWindow(), &strip) && PtInRect(&strip, c)) g_afterMenu = false;
    if (g_afterMenu) return;
    const bool away = g_left.Active() && m != g_leftMonitor;   // it left for another monitor
    g_leftMonitor = m;
    const float fromEdge = away ? std::numeric_limits<float>::max() : float(c.x - r.left) / scale;
    if (held && !SwitcherOpen()) {   // a drag shows and opens nothing, but the hint goes with the cursor all the same
        if (g_left.Active() && fromEdge > g_column) CloseSwitcher(true);
        return;
    }
    switch (g_left.Update(fromEdge, float(c.y - r.top) / scale, float(r.bottom - r.top) / scale, !held)) {
    case CornerEvent::Hint:
        if (!SwitcherHint(m)) g_left.Reset();
        break;
    case CornerEvent::Open:
        OpenSwitcher(m, true);
        if (!SwitcherOpen()) CloseSwitcher(true);   // there is no window for it: the corner begins anew once the cursor has left it
        break;
    case CornerEvent::Hide:
        CloseSwitcher(true);
        break;
    case CornerEvent::None:
        break;
    }
}
}   // namespace

void PollCorners(POINT c) {
    PollSwitcher(c);
    g_afterMenu = SwitcherOpen() && (g_afterMenu || MenuOpen() || SwitcherDragging());   // here, so that also a menu right after a touch is seen
    if (TouchedLately()) {   // a touch moved the cursor: corners are for pointing, not touch [C]
        ResetStartCorner();  // no tip stays up, and a tap on the corner's pixel shows none later
        if (!SwitcherOpen()) {   // the same for the top-left corner
            CloseSwitcher(true);
            g_left.Reset();
        }
        return;
    }
    const HMONITOR m = MonitorAt(c);
    MONITORINFO mi{sizeof mi};
    UINT dpiX = 96, dpiY = 96;
    if (!GetMonitorInfoW(m, &mi) || FAILED(GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) return;
    const float scale = float(dpiX) / 96.0f;
    const RECT& r = mi.rcMonitor;
    const bool held = ui::MouseButtonHeld();
    if (held && !g_corner.Active()) {   // dragging a window, scrollbar or file into a corner shows nothing [U]
        g_corner.Reset();               // nor does letting go there: the corner counts again once the cursor has left it
        if (!g_left.Active()) g_left.Reset();
        else if (!SwitcherOpen()) PollSwitcherCorner(c, m, r, scale, held);   // a press in the strip and out of it goes on
        if (!g_tip.Showing()) g_tip.Reset();   // a press on the tip itself goes on
        return;
    }
    if (ui::UiScale() != g_cornerScale) {   // the charms size changed: the bar column is wider or narrower now
        g_cornerScale = ui::UiScale();
        g_corner = HotCorner{CornerParams{g_size, 24, 8, look::kBarWidth * g_cornerScale}};
    }
    if (const float column = SwitcherWidth(m) + 24; column != g_column && !g_left.Active()) {   // another size, or a monitor with other proportions
        g_column = column;
        g_left = HotCorner{CornerParams{.cornerDip = g_size, .barDip = column, .bottom = false}};
    }
    if (m != g_monitor) {   // the cursor went to another monitor
        if (g_corner.Active()) CharmsMouseLeave();
        g_corner.Reset();
        if (g_tip.Showing()) HideStartTip();
        g_tip.Reset();
        g_monitor = m;
    }
    PollSwitcherCorner(c, m, r, scale, held);   // before the others: what it shows goes before theirs comes
    const bool inLeftCorner = c.x == r.left && float(r.bottom - 1 - c.y) / scale < g_size;   // the bottom-left corner: Start's tip
    const bool onTip = c.x >= r.left && c.x < r.left + g_tipPx && c.y >= r.bottom - g_tipPx && c.y < r.bottom;
    if (SwitcherOpen()) {
        ResetStartCorner();   // its own Start button is there; no tip comes later either, before the cursor has left
    } else switch (g_tip.Update(inLeftCorner, onTip)) {
    case TipEvent::Show:
        g_tipPx = ShowStartTip(m);
        break;
    case TipEvent::Hide:
        HideStartTip();
        break;
    case TipEvent::None:
        break;
    }
    switch (g_corner.Update(float(r.right - 1 - c.x) / scale, float(c.y - r.top) / scale,
                            float(r.bottom - r.top) / scale, true, OnCharmsHint(c), held)) {
    case CornerEvent::Hint:
        if (!CharmsHint(m)) g_corner.Reset();   // already open some other way
        break;
    case CornerEvent::Open:
        CharmsMouseOpen();
        break;
    case CornerEvent::Hide:
        CharmsMouseLeave();
        break;
    case CornerEvent::None:
        break;
    }
}

void SetCornerSize(float dip) {
    if (g_size.exchange(dip) != dip) g_column = g_cornerScale = 0;   // the next poll makes them anew
}

void RefreshCorners() { HookMouse(GetSystemMetrics(SM_CMONITORS) > 1 ? StopInCorner : nullptr); }

void ResetCorners() { g_corner.Reset(); }
void ResetSwitcherCorner() {
    if (g_left.Active()) g_left.Reset();   // else the cursor has left it: it counts again
}

void ResetStartCorner() {
    if (g_tip.Showing()) HideStartTip();
    g_tip.Reset();
}
