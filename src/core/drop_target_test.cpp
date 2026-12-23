#include "drop_target.h"
#include <map>
#include <random>
#include "layout_edit.h"
#include "start_grid.h"
#include "check.h"

int main() {
    // A group that grows pushes the later ones right.
    CHECK(PlacesWith({{TileSize::Medium, TileSize::Medium, TileSize::Medium, TileSize::Medium}, {TileSize::Medium}, {TileSize::Medium}},
                     {0, 390, 620}, {2, 0}, {false, {0, 4}}, 2).groups == std::vector<float>{0, 550, 780});
    // It lands where it showed: whatever is dropped where, each tile is drawn in its group where the drag had it.
    std::mt19937 random(1);
    const auto any = [&](size_t n) { return size_t(random() % n); };
    for (int i = 0; i < 2000; ++i) {
        StartLayout l;
        std::vector<std::vector<TileSize>> sizes;
        std::map<std::wstring, size_t> number;   // the app's tile, numbered through all groups
        for (size_t g = 0, groups = 1 + any(4); g < groups; ++g) {
            l.groups.emplace_back();
            sizes.emplace_back();
            for (size_t t = 0, tiles = 1 + any(9); t < tiles; ++t) {
                const TileSize size = TileSize(any(4));
                const std::wstring app = std::to_wstring(number.size());
                number.emplace(app, number.size());
                l.groups[g].tiles.push_back({app, size});
                sizes[g].push_back(size);
            }
        }
        const int rows = 2 + int(any(5));
        const std::vector<GroupRects> placed = PlaceTiles(sizes, rows);
        std::vector<float> lefts;
        for (const GroupRects& g : placed) lefts.push_back(g.x);
        TileRef from{any(sizes.size()), 0};
        from.tile = any(sizes[from.group].size());
        const float x = float(any(size_t(GridWidth(placed)) + 120)) - 60, y = float(any(size_t(rows) * 160));
        const Drop to = FindDrop(sizes, from, rows, x, x, y);
        if (to.newGroup) continue;
        const DragPlaces shown = PlacesWith(sizes, lefts, from, to, rows);
        MoveTile(l, from, to.before);
        for (const TileGroup& g : l.groups) {
            std::vector<TileSize> now;
            for (const Tile& t : g.tiles) now.push_back(t.size);
            const GroupRects r = PlaceTiles({now}, rows)[0];
            for (size_t t = 0; t < g.tiles.size(); ++t)
                CHECK(shown.tiles[number.at(g.tiles[t].app)] == std::pair(r.tiles[t].x, r.tiles[t].y));
        }
        for (size_t g = 0; g < lefts.size(); ++g) CHECK(shown.groups[g] >= lefts[g]);   // none moves left under the finger
    }

    using enum TileSize;
    {   // The second of three mediums held where it would make a new group: it has no place of its own yet. The other two
        // close up, one column of two by two still 310 wide, so the next group stays at 390.
        const DragPlaces p = PlacesWith({{Medium, Medium, Medium}, {Medium}}, {0, 390}, {0, 1}, {true, {1, 0}}, 2);
        CHECK(p.groups == std::vector<float>{0, 390});
        CHECK(p.tiles == (std::vector<std::pair<float, float>>{{0.f, 0.f}, {0.f, 0.f}, {160.f, 0.f}, {0.f, 0.f}}));
    }
    // four mediums, two rows: (0,0) (160,0) (0,160) (160,160), each 150 square; held at the centre
    const std::vector<std::vector<TileSize>> four = {{Medium, Medium, Medium, Medium}};
    CHECK(FindDrop(four, {0, 0}, 2, 75, 75, 75) == (Drop{false, {0, 0}}));       // where it is
    CHECK(FindDrop(four, {0, 0}, 2, 235, 235, 235) == (Drop{false, {0, 4}}));    // the last place
    CHECK(FindDrop(four, {0, 0}, 2, 235, 235, 75) == (Drop{false, {0, 2}}));     // the second place
    CHECK(FindDrop(four, {0, 3}, 2, 75, 75, 75) == (Drop{false, {0, 0}}));       // the first
    CHECK(FindDrop(four, {0, 3}, 2, 200, 200, 260) == (Drop{false, {0, 3}}));    // near its own: stays
    CHECK(FindDrop(four, {0, 2}, 2, 75, 75, 155) == (Drop{false, {0, 2}}));      // as close to the first place: its own wins the tie

    // two groups: 0-310 and 390-540
    const std::vector<std::vector<TileSize>> two = {{Medium, Medium}, {Medium}};
    CHECK(FindDrop(two, {0, 0}, 4, 350, 350, 75) == (Drop{true, {1, 0}}));       // between them
    CHECK(FindDrop(two, {0, 0}, 4, 325, 325, 75) == (Drop{false, {0, 2}}));      // 15 DIP off the first: still in it
    CHECK(FindDrop(two, {0, 0}, 4, 330, 330, 75) == (Drop{false, {0, 2}}));      // 20 DIP off is still in it ...
    CHECK(FindDrop(two, {0, 0}, 4, 331, 331, 75) == (Drop{true, {1, 0}}));       // ... and 21 isn't
    CHECK(FindDrop(two, {0, 0}, 4, 375, 375, 75) == (Drop{false, {1, 0}}));      // 15 DIP off the second
    CHECK(FindDrop(two, {0, 0}, 4, 600, 600, 75) == (Drop{true, {2, 0}}));       // after the last
    CHECK(FindDrop(two, {1, 0}, 4, -40, -40, 75) == (Drop{true, {0, 0}}));       // before the first
    CHECK(FindDrop(two, {0, 0}, 4, 465, 465, 75) == (Drop{false, {1, 0}}));      // onto the other group's tile
    CHECK(FindDrop(two, {1, 0}, 4, 75, 75, 400) == (Drop{false, {0, 2}}));       // below the first group's tiles: its end

    // the pointer, not the tile's centre, picks the group: a wide tile held by its left end
    CHECK(FindDrop({{Medium}, {Wide}}, {1, 0}, 4, -30, 120, 75) == (Drop{true, {0, 0}}));
    // the end of a full column is the top of a new one, reached from just beside the group
    const std::vector<std::vector<TileSize>> full = {{Medium, Medium, Medium, Medium}, {Medium}};
    CHECK(FindDrop(full, {1, 0}, 2, 325, 325, 75) == (Drop{false, {0, 4}}));

    // a wide tile among mediums lands on even places only, and a small one shares a medium's place
    const std::vector<std::vector<TileSize>> mixed = {{Wide, Medium, Small, Small}};
    CHECK(FindDrop(mixed, {0, 0}, 4, 155, 155, 235) == (Drop{false, {0, 2}}));   // under the medium; the end is as close, but later
    CHECK(FindDrop(mixed, {0, 3}, 4, 35, 35, 195) == (Drop{false, {0, 1}}));     // under the wide one, before the medium

    CHECK(FindDrop({{Medium}}, {0, 0}, 4, 75, 75, 75) == (Drop{false, {0, 0}}));   // the only tile

    // In the layout. a b and c show; h are hidden: [h a h b h] [h] [c] [h]
    StartLayout l;
    for (const std::wstring tiles : {L"hahbh", L"h", L"c", L"h"}) {
        l.groups.emplace_back();
        for (const wchar_t t : tiles) l.groups.back().tiles.push_back({std::wstring(1, t)});
    }
    const std::vector<std::vector<TileRef>> shown = {{{0, 1}, {0, 3}}, {{2, 0}}};
    const TileRef a = {0, 0}, c = {1, 0};
    CHECK(DropInLayout(l, shown, c, {false, {0, 0}}) == (Drop{false, {0, 1}}));   // before a: after the hidden one there
    CHECK(DropInLayout(l, shown, c, {false, {0, 1}}) == (Drop{false, {0, 3}}));   // before b: after the hidden one between
    CHECK(DropInLayout(l, shown, c, {false, {0, 2}}) == (Drop{false, {0, 5}}));   // the end: after the last hidden one
    CHECK(DropInLayout(l, shown, a, {false, {0, 2}}) == (Drop{false, {0, 5}}));   // ... also in its own group
    CHECK(DropInLayout(l, shown, a, {false, {1, 0}}) == (Drop{false, {2, 0}}));   // past the group that doesn't show
    CHECK(DropInLayout(l, shown, a, {true, {0, 0}}) == (Drop{true, {0, 0}}));     // a new group: before the first
    CHECK(DropInLayout(l, shown, a, {true, {1, 0}}) == (Drop{true, {2, 0}}));     // between: just before the shown one
    CHECK(DropInLayout(l, shown, a, {true, {2, 0}}) == (Drop{true, {4, 0}}));     // the end: after the hidden one too
    CHECK(!DropInLayout(l, shown, a, {false, a}) && !DropInLayout(l, shown, c, {false, c}));                 // its own place
    CHECK(!DropInLayout(l, shown, c, {true, {1, 0}}) && !DropInLayout(l, shown, c, {true, {2, 0}}));         // alone, beside its group
    CHECK(DropInLayout(l, shown, c, {true, {0, 0}}) == (Drop{true, {0, 0}}));     // alone, but elsewhere

    // Groups. a b c d show, with other widths; h are hidden: h a h b c h d h. Their centres: 75, 385, 850, 1235.
    StartLayout g;
    for (const std::wstring name : {L"h", L"a", L"h", L"b", L"c", L"h", L"d", L"h"}) g.groups.push_back({name, {}});
    const std::vector<GroupSpan> spans = {{1, 0, 150}, {3, 230, 540}, {4, 620, 1080}, {6, 1160, 1310}};
    const auto dropped = [&](size_t dragged, float x) {   // the layout after it
        StartLayout l = g;
        MoveGroup(l, spans[dragged].group, FindGroupDrop(spans, dragged, x, l.groups.size()));
        std::wstring s;
        for (const TileGroup& t : l.groups) s += t.name;
        return s;
    };
    CHECK(dropped(2, -500) == L"hcahbhdh");    // the first: before a, after the hidden one there
    CHECK(dropped(3, 74) == L"hdahbchh");      // just left of a's centre ...
    CHECK(dropped(3, 76) == L"hahdbchh");      // ... and just right of it: between, before b
    CHECK(dropped(0, 386) == L"hhbachdh");     // past b's centre: before c, over the hidden one
    CHECK(dropped(0, 900) == L"hhbchadh");     // past c's: just before d, after the hidden one between
    CHECK(dropped(0, 5000) == L"hhbchdha");    // the last: after the hidden one there too
    CHECK(dropped(2, 1236) == L"hahbhdhc");
    // Its own place, wherever it is between its neighbours' centres, and with a hidden group beside it: no change
    CHECK(FindGroupDrop(spans, 0, -900, 8) == 1 && FindGroupDrop(spans, 0, 384, 8) == 1);
    CHECK(FindGroupDrop(spans, 1, 76, 8) == 3 && FindGroupDrop(spans, 1, 849, 8) == 3);
    CHECK(FindGroupDrop(spans, 2, 386, 8) == 4 && FindGroupDrop(spans, 2, 1234, 8) == 4);
    CHECK(FindGroupDrop(spans, 3, 851, 8) == 6 && FindGroupDrop(spans, 3, 9000, 8) == 6);
    CHECK(FindGroupDrop({{2, 0, 150}}, 0, 700, 5) == 2);   // the only one
}
