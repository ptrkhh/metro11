#include "edge_geometry.h"
#include <algorithm>
#include <cmath>

static float ToDip(LONG px, UINT dpi) { return float(px) * 96.0f / float(dpi); }

RECT StripRect(Edge e, const RECT& m, UINT dpi, float widthDip) {
    const LONG w = std::max(1L, std::lround(widthDip * float(dpi) / 96.0f));
    return e == Edge::Left ? RECT{m.left, m.top, m.left + w, m.bottom} : RECT{m.right - w, m.top, m.right, m.bottom};
}

float InwardDip(Edge e, const RECT& m, UINT dpi, POINT p) {
    return e == Edge::Left ? ToDip(p.x - m.left, dpi) : ToDip(m.right - p.x, dpi);
}

bool StripShouldReturn(const RECT& s, UINT dpi, float marginDip, POINT c) {
    const LONG dx = std::max({s.left - c.x, 0L, c.x - (s.right - 1)});
    const LONG dy = std::max({s.top - c.y, 0L, c.y - (s.bottom - 1)});
    return ToDip(std::max(dx, dy), dpi) > marginDip;
}
