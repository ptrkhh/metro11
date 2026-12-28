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

RECT OnOtherMonitor(const RECT& r, const RECT& from, const RECT& to) {
    const auto place = [](LONG& a, LONG& z, LONG from0, LONG from1, LONG to0, LONG to1) {
        const LONG size = z - a, before = a - from0, after = from1 - z;
        if (before * 10 < size && after * 10 < size) {
            a = to0 + before;
            z = to1 - after;
            return;
        }
        const LONG now = std::min(size, to1 - to0);
        a = to0 + std::lround(double(before) / double(before + after) * double(to1 - to0 - now));
        z = a + now;
    };
    RECT at = r;
    place(at.left, at.right, from.left, from.right, to.left, to.right);
    place(at.top, at.bottom, from.top, from.bottom, to.top, to.bottom);
    return at;
}

bool StopsInCorner(const RECT& m, LONG px, POINT& to) {
    const POINT at{std::clamp(to.x, m.left, m.right - 1), std::clamp(to.y, m.top, m.bottom - 1)};
    const bool across = to.x != at.x && (at.y < m.top + px || at.y >= m.bottom - px);
    const bool down = to.y != at.y && (at.x < m.left + px || at.x >= m.right - px);
    if (across || down) to = at;
    return across || down;
}

bool EdgeSlide::Holds(const RECT& m, LONG cornerPx, LONG columnPx, LONG pushPx, POINT from, POINT& to) {
    const bool top = from.y < m.top + cornerPx, bottom = from.y >= m.bottom - cornerPx;
    if (from.x == m.left && top) {   // the bottom-left corner has only Start's tip: no sliding there
        side_ = Side::Left;
        push_ = 0;
    } else if (from.x == m.right - 1 && (top || bottom)) {
        side_ = Side::Right;
        push_ = 0;
    }
    if (side_ == Side::None) return false;
    const auto beyond = [&](LONG x) { return side_ == Side::Left ? m.left - x : x - (m.right - 1); };   // negative: inside
    push_ = std::max(0L, push_ + beyond(to.x) - std::abs(to.y - from.y));
    if (-beyond(from.x) > columnPx || push_ > pushPx) {
        side_ = Side::None;
        return false;
    }
    if (beyond(to.x) <= 0) return false;
    to = {std::clamp(to.x, m.left, m.right - 1), std::clamp(to.y, m.top, m.bottom - 1)};
    return true;
}

POINT OnMonitor(float x, float y, DWORD orientation, const RECT& m) {
    float across = x, down = y;   // 0 to 1 from the screen's left and top
    if (orientation == DMDO_90) across = 1 - y, down = x;
    if (orientation == DMDO_180) across = 1 - x, down = 1 - y;
    if (orientation == DMDO_270) across = y, down = 1 - x;
    const auto at = [](float share, LONG from, LONG to) { return from + std::lround(std::clamp(share, 0.0f, 1.0f) * float(to - from - 1)); };
    return {at(across, m.left, m.right), at(down, m.top, m.bottom)};
}
