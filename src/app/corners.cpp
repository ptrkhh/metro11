#include "corners.h"
#include <shellscalingapi.h>
#include "charms.h"
#include "edges.h"
#include "hot_corner.h"
#include "look.h"

namespace {
HotCorner g_corner{CornerParams{8, 24, 8, look::kBarWidth}};
HMONITOR g_monitor = nullptr;
}   // namespace

void PollCorners(POINT c) {
    if (TouchedLately()) return;   // a touch moved the cursor: corners are for pointing, not touch [C]
    const HMONITOR m = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
    if (m != g_monitor) {   // the cursor went to another monitor
        if (g_corner.Active()) CharmsMouseLeave();
        g_corner.Reset();
        g_monitor = m;
    }
    MONITORINFO mi{sizeof mi};
    UINT dpiX = 96, dpiY = 96;
    if (!GetMonitorInfoW(m, &mi) || FAILED(GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) return;
    const float scale = float(dpiX) / 96.0f;
    const RECT& r = mi.rcMonitor;
    const bool outer = !MonitorFromPoint({r.right, c.y}, MONITOR_DEFAULTTONULL);   // no monitor beyond this edge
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
