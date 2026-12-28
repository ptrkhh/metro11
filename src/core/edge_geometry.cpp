#include "edge_geometry.h"
#include <algorithm>
#include <cmath>

static float ToDip(LONG px, UINT dpi) { return float(px) * 96.0f / float(dpi); }

RECT StripRect(Edge e, const RECT& m, UINT dpi, float widthDip) {
    const LONG w = std::max(1L, std::lround(widthDip * float(dpi) / 96.0f));
    if (e == Edge::Top) return {m.left, m.top, m.right, m.top + w};
    return e == Edge::Left ? RECT{m.left, m.top, m.left + w, m.bottom} : RECT{m.right - w, m.top, m.right, m.bottom};
}

float InwardDip(Edge e, const RECT& m, UINT dpi, POINT p) {
    if (e == Edge::Top) return ToDip(p.y - m.top, dpi);
    return e == Edge::Left ? ToDip(p.x - m.left, dpi) : ToDip(m.right - p.x, dpi);
}

bool StripShouldReturn(const RECT& s, UINT dpi, float marginDip, POINT c) {
    const LONG dx = std::max({s.left - c.x, 0L, c.x - (s.right - 1)});
    const LONG dy = std::max({s.top - c.y, 0L, c.y - (s.bottom - 1)});
    return ToDip(std::max(dx, dy), dpi) > marginDip;
}

bool StopsInCorner(const RECT& m, LONG px, POINT& to) {
    const POINT at{std::clamp(to.x, m.left, m.right - 1), std::clamp(to.y, m.top, m.bottom - 1)};
    const bool across = to.x != at.x && (at.y < m.top + px || at.y >= m.bottom - px);
    const bool down = to.y != at.y && (at.x < m.left + px || at.x >= m.right - px);
    if (across || down) to = at;
    return across || down;
}

POINT OnMonitor(float x, float y, DWORD orientation, const RECT& m) {
    float across = x, down = y;   // 0 to 1 from the screen's left and top
    if (orientation == DMDO_90) across = 1 - y, down = x;
    if (orientation == DMDO_180) across = 1 - x, down = 1 - y;
    if (orientation == DMDO_270) across = y, down = 1 - x;
    const auto at = [](float share, LONG from, LONG to) { return from + std::lround(std::clamp(share, 0.0f, 1.0f) * float(to - from - 1)); };
    return {at(across, m.left, m.right), at(down, m.top, m.bottom)};
}
