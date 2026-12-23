#include "layout_edit.h"
#include <windows.h>
#include <algorithm>
#include <cwctype>

namespace {
bool Has(const StartLayout& l, TileRef t) { return t.group < l.groups.size() && t.tile < l.groups[t.group].tiles.size(); }
}   // namespace

void ResizeTile(StartLayout& l, TileRef t, TileSize size) {
    if (Has(l, t)) l.groups[t.group].tiles[t.tile].size = size;
}

void UnpinTile(StartLayout& l, TileRef t) {
    if (!Has(l, t)) return;
    auto& tiles = l.groups[t.group].tiles;
    tiles.erase(tiles.begin() + t.tile);
    if (tiles.empty()) l.groups.erase(l.groups.begin() + t.group);
}

TileRef MoveTile(StartLayout& l, TileRef from, TileRef before) {
    if (!Has(l, from) || before.group >= l.groups.size() || before.tile > l.groups[before.group].tiles.size()) return from;
    auto& source = l.groups[from.group].tiles;
    Tile tile = std::move(source[from.tile]);
    source.erase(source.begin() + from.tile);
    if (before.group == from.group && before.tile > from.tile) --before.tile;
    auto& target = l.groups[before.group].tiles;
    target.insert(target.begin() + before.tile, std::move(tile));
    if (source.empty()) {
        l.groups.erase(l.groups.begin() + from.group);
        if (before.group > from.group) --before.group;
    }
    return before;
}

TileRef MoveTileToNewGroup(StartLayout& l, TileRef from, size_t before) {
    if (!Has(l, from) || before > l.groups.size()) return from;
    if (l.groups[from.group].tiles.size() == 1 && (before == from.group || before == from.group + 1)) return from;
    l.groups.insert(l.groups.begin() + before, TileGroup{});
    if (from.group >= before) ++from.group;
    return MoveTile(l, from, {before, 0});
}

void MoveGroup(StartLayout& l, size_t from, size_t before) {
    if (from >= l.groups.size() || before > l.groups.size()) return;
    const auto first = l.groups.begin();
    if (before < from) std::rotate(first + before, first + from, first + from + 1);
    else std::rotate(first + from, first + from + 1, first + (std::max)(before, from + 1));
}

void RenameGroup(StartLayout& l, size_t group, std::wstring name) {
    if (group >= l.groups.size()) return;
    name.erase(0, std::find_if_not(name.begin(), name.end(), iswspace) - name.begin());
    if (name.size() > 64) name.resize(64);
    if (!name.empty() && IS_HIGH_SURROGATE(name.back())) name.pop_back();   // never half a character: cut here, or by the text field
    while (!name.empty() && iswspace(name.back())) name.pop_back();
    l.groups[group].name = std::move(name);
}
