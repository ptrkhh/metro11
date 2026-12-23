#include "drop_target.h"
#include <algorithm>
#include <cmath>
#include "start_grid.h"

Drop FindDrop(const std::vector<std::vector<TileSize>>& groups, TileRef dragged, int rows, float pointerX, float x, float y) {
    const std::vector<GroupRects> shown = PlaceTiles(groups, rows);
    size_t near = 0;
    float off = 0;   // how far the pointer is from group `near`: negative to its left, positive to its right
    for (size_t i = 0; i < shown.size(); ++i) {
        const float d = pointerX - std::clamp(pointerX, shown[i].x, shown[i].x + shown[i].width);
        if (i == 0 || std::abs(d) < std::abs(off)) near = i, off = d;
    }
    if (std::abs(off) > 20) return {true, {off < 0 ? near : near + 1, 0}};

    const bool own = near == dragged.group;
    const TileSize size = groups[dragged.group][dragged.tile];
    std::vector<TileSize> others = groups[near];
    if (own) others.erase(others.begin() + ptrdiff_t(dragged.tile));
    // The squared distance from (x, y) to the tile's centre with the tile at place p among the others.
    const auto distance = [&](size_t p) {
        std::vector<TileSize> with = others;
        with.insert(with.begin() + ptrdiff_t(p), size);
        const TileRect r = PlaceTiles({with}, rows)[0].tiles[p];
        const float dx = shown[near].x + r.x + r.w / 2 - x, dy = r.y + r.h / 2 - y;
        return dx * dx + dy * dy;
    };
    // Its own place is tried first, so that it wins a tie; another must be closer by more than rounding.
    size_t best = own ? dragged.tile : 0;
    float least = distance(best);
    for (size_t p = 0; p <= others.size(); ++p)
        if (const float d = distance(p); d < least - 0.5f) best = p, least = d;
    if (!own) return {false, {near, best}};
    // `before` numbers places with the dragged tile still in the group.
    return {false, {near, best <= dragged.tile ? best : best + 1}};
}

DragPlaces PlacesWith(const std::vector<std::vector<TileSize>>& groups, const std::vector<float>& lefts, TileRef from,
                      const Drop& to, int rows) {
    struct Numbered {
        size_t number;
        TileSize size;
    };
    std::vector<std::vector<Numbered>> now;
    size_t count = 0;
    for (const auto& g : groups) {
        now.emplace_back();
        for (const TileSize size : g) now.back().push_back({count++, size});
    }
    const Numbered lifted = now[from.group][from.tile];
    now[from.group].erase(now[from.group].begin() + ptrdiff_t(from.tile));
    if (!to.newGroup) {
        const bool past = to.before.group == from.group && to.before.tile > from.tile;   // numbered with the tile still there
        std::vector<Numbered>& g = now[to.before.group];
        g.insert(g.begin() + ptrdiff_t(to.before.tile - past), lifted);
    }
    // Each group is placed by itself, as FindDrop measures, from the left edge it had: what the pointer is over stays there.
    DragPlaces places;
    places.tiles.resize(count);
    float free = 0;   // from here on there is room for the next group
    for (size_t g = 0; g < now.size(); ++g) {
        std::vector<TileSize> sizes;
        for (const Numbered& t : now[g]) sizes.push_back(t.size);
        const GroupRects r = PlaceTiles({sizes}, rows)[0];
        const float left = std::max(lefts[g], free);
        places.groups.push_back(left);
        for (size_t t = 0; t < now[g].size(); ++t) places.tiles[now[g][t].number] = {r.tiles[t].x, r.tiles[t].y};
        if (r.width > 0) free = left + r.width + kGroupGap;
    }
    return places;
}

size_t FindGroupDrop(const std::vector<GroupSpan>& shown, size_t dragged, float x, size_t groups) {
    size_t next = 0;   // the one it goes before
    while (next < shown.size() && (next == dragged || (shown[next].left + shown[next].right) / 2 <= x)) ++next;
    if (next == dragged + 1) return shown[dragged].group;
    return next < shown.size() ? shown[next].group : groups;
}

std::optional<Drop> DropInLayout(const StartLayout& l, const std::vector<std::vector<TileRef>>& shown, TileRef dragged, const Drop& drop) {
    const auto [g, t] = drop.before;
    if (drop.newGroup) {
        if (shown[dragged.group].size() == 1 && (g == dragged.group || g == dragged.group + 1)) return std::nullopt;
        return Drop{true, {g < shown.size() ? shown[g][0].group : l.groups.size(), 0}};
    }
    if (drop.before == dragged) return std::nullopt;
    const size_t group = shown[g][0].group;
    return Drop{false, {group, t < shown[g].size() ? shown[g][t].tile : l.groups[group].tiles.size()}};
}
