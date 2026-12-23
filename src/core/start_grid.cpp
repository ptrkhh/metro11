#include "start_grid.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace {
struct Units {
    int w, h;
};
Units UnitsOf(TileSize s) {
    switch (s) {
    case TileSize::Small: return {1, 1};
    case TileSize::Medium: return {2, 2};
    case TileSize::Wide: return {4, 2};
    case TileSize::Large: return {4, 4};
    }
    return {2, 2};
}

// One column: 4 units wide, `height` units tall.
struct Column {
    std::vector<std::array<bool, 4>> used;
    explicit Column(int height) : used(size_t(height)) {}
    bool Free(int x, int y, Units u) const {
        if (y + u.h > int(used.size()) || x + u.w > 4) return false;
        for (int j = y; j < y + u.h; ++j)
            for (int i = x; i < x + u.w; ++i)
                if (used[size_t(j)][size_t(i)]) return false;
        return true;
    }
    void Take(int x, int y, Units u) {
        for (int j = y; j < y + u.h; ++j)
            for (int i = x; i < x + u.w; ++i) used[size_t(j)][size_t(i)] = true;
    }
    bool Find(Units u, int& x, int& y) const {   // first fit from the top, on even units
        for (y = 0; y + u.h <= int(used.size()); y += 2)
            for (x = 0; x + u.w <= 4; x += 2)
                if (Free(x, y, u)) return true;
        return false;
    }
};

TileRect Rect(int column, int x, int y, Units u) {
    return {float(column * 4 + x) * kTileUnit, float(y) * kTileUnit, float(u.w) * kTileUnit - kTileGap,
            float(u.h) * kTileUnit - kTileGap};
}
}   // namespace

int StartRows(float heightDip) {
    return std::clamp(int(std::floor((heightDip - 215.0f) / 160.0f)), 2, 6);
}

std::vector<GroupRects> PlaceTiles(const std::vector<std::vector<TileSize>>& groups, int rows) {
    std::vector<GroupRects> out;
    float x = 0;
    for (const auto& sizes : groups) {
        GroupRects g;
        g.x = x;
        std::vector<Column> columns;
        int smallColumn = -1, smallX = 0, smallY = 0, smallNext = 4;   // the medium cell small tiles are filling
        for (const TileSize size : sizes) {
            if (columns.empty()) columns.emplace_back(rows * 2);
            const int c = int(columns.size()) - 1;
            const Units u = UnitsOf(size);
            if (size == TileSize::Small && smallColumn == c && smallNext < 4) {
                g.tiles.push_back(Rect(c, smallX + smallNext % 2, smallY + smallNext / 2, u));
                ++smallNext;
                continue;
            }
            const Units cell = size == TileSize::Small ? Units{2, 2} : u;
            int cx = 0, cy = 0;
            if (!columns.back().Find(cell, cx, cy)) {
                columns.emplace_back(rows * 2);
                columns.back().Find(cell, cx, cy);   // a fresh column fits anything up to large (rows >= 2)
            }
            const int col = int(columns.size()) - 1;
            columns.back().Take(cx, cy, cell);
            if (size == TileSize::Small) {
                smallColumn = col, smallX = cx, smallY = cy, smallNext = 1;
            }
            g.tiles.push_back(Rect(col, cx, cy, u));
        }
        for (const TileRect& r : g.tiles) g.width = std::max(g.width, r.x + r.w);   // as wide as its tiles reach
        for (TileRect& r : g.tiles) r.x += x;
        if (g.width > 0) x += g.width + kGroupGap;
        out.push_back(std::move(g));
    }
    return out;
}

float GridWidth(const std::vector<GroupRects>& groups) {
    float right = 0;
    for (const GroupRects& g : groups)
        if (g.width > 0) right = g.x + g.width;
    return right;
}

int NextTile(const std::vector<TileRect>& tiles, int from, Way way) {
    const TileRect& a = tiles[size_t(from)];
    const bool level = way == Way::Left || way == Way::Right;
    int best = from;
    float least = 0;
    for (size_t i = 0; i < tiles.size(); ++i) {
        const TileRect& b = tiles[i];
        const bool past = way == Way::Right  ? b.x >= a.x + a.w
                          : way == Way::Left ? b.x + b.w <= a.x
                          : way == Way::Down ? b.y >= a.y + a.h
                                             : b.y + b.h <= a.y;
        if (!past) continue;   // wholly that way, so Left never lands on a tile below
        const float dx = std::abs(b.x + b.w / 2 - a.x - a.w / 2), dy = std::abs(b.y + b.h / 2 - a.y - a.h / 2);   // centre to centre
        const float distance = level ? dx + 2 * dy : dy + 2 * dx;
        // Of equally near ones the first: another must be nearer by more than rounding.
        if (best == from || distance < least - 0.5f) best = int(i), least = distance;
    }
    return best;
}
