#include "strip_geometry.h"
#include <algorithm>
#include <cmath>

static float ToDip(LONG px, UINT dpi) { return float(px) * 96.0f / float(dpi); }

RECT StripRect(Edge e, const RECT& m, UINT dpi, float widthDip) {
    const LONG w = std::max(1L, std::lround(widthDip * float(dpi) / 96.0f));
    switch (e) {
    case Edge::Left: return {m.left, m.top, m.left + w, m.bottom};
    case Edge::Right: return {m.right - w, m.top, m.right, m.bottom};
    default: return {m.left + w, m.top, m.right - w, m.top + w};
    }
}

float InwardDip(Edge e, const RECT& m, UINT dpi, POINT p) {
    switch (e) {
    case Edge::Left: return ToDip(p.x - m.left, dpi);
    case Edge::Right: return ToDip(m.right - p.x, dpi);
    default: return ToDip(p.y - m.top, dpi);
    }
}

bool StripShouldReturn(const RECT& s, UINT dpi, float marginDip, POINT c) {
    const LONG dx = std::max({s.left - c.x, 0L, c.x - (s.right - 1)});
    const LONG dy = std::max({s.top - c.y, 0L, c.y - (s.bottom - 1)});
    return ToDip(std::max(dx, dy), dpi) > marginDip;
}
