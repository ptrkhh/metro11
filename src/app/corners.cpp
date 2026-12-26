#include "corners.h"
#include <shellscalingapi.h>
#include "charms.h"
#include "edges.h"
#include "hot_corner.h"
#include "look.h"
#include "start_corner.h"
#include "start_tip.h"
#include "switcher.h"
#include "ui.h"

namespace {
HotCorner g_corner{CornerParams{8, 24, 8, look::kBarWidth}};
float g_cornerScale = 1;   // the charms size g_corner was made for: its bar column is the bar's width in Windows' DIPs
HMONITOR g_monitor = nullptr;
StartCorner g_tip;
LONG g_tipPx = 0;   // the side of the tip's window, from its last showing
}   // namespace

void PollCorners(POINT c) {
    if (TouchedLately()) {   // a touch moved the cursor: corners are for pointing, not touch [C]
        ResetStartCorner();  // no tip stays up, and a tap on the corner's pixel shows none later
        return;
    }
    const bool held = ((GetAsyncKeyState(VK_LBUTTON) | GetAsyncKeyState(VK_RBUTTON) | GetAsyncKeyState(VK_MBUTTON)) & 0x8000) != 0;
    if (held && !g_corner.Active()) {   // dragging a window, scrollbar or file into a corner shows nothing [U]
        g_corner.Reset();               // nor does letting go there: the corner counts again once the cursor has left it
        if (!g_tip.Showing()) g_tip.Reset();   // a press on the tip itself goes on
        return;
    }
    if (ui::UiScale() != g_cornerScale) {   // the charms size changed: the bar column is wider or narrower now
        g_cornerScale = ui::UiScale();
        g_corner = HotCorner{CornerParams{8, 24, 8, look::kBarWidth * g_cornerScale}};
    }
    const HMONITOR m = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
    if (m != g_monitor) {   // the cursor went to another monitor
        if (g_corner.Active()) CharmsMouseLeave();
        g_corner.Reset();
        if (g_tip.Showing()) HideStartTip();
        g_tip.Reset();
        g_monitor = m;
    }
    MONITORINFO mi{sizeof mi};
    UINT dpiX = 96, dpiY = 96;
    if (!GetMonitorInfoW(m, &mi) || FAILED(GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) return;
    const float scale = float(dpiX) / 96.0f;
    const RECT& r = mi.rcMonitor;
    const bool outer = !MonitorFromPoint({r.right, c.y}, MONITOR_DEFAULTTONULL);   // no monitor beyond this edge
    // The bottom-left corner: Start's tip. Its pixel counts only on outer edges, as the right corners do.
    const bool leftOuter = !MonitorFromPoint({r.left - 1, c.y}, MONITOR_DEFAULTTONULL) &&
                           !MonitorFromPoint({c.x, r.bottom}, MONITOR_DEFAULTTONULL);
    const bool inLeftCorner = leftOuter && c.x == r.left && c.y == r.bottom - 1;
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
                            float(r.bottom - r.top) / scale, outer)) {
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

void ResetCorners() { g_corner.Reset(); }

void ResetStartCorner() {
    if (g_tip.Showing()) HideStartTip();
    g_tip.Reset();
}
