#include "drop_target.h"
#include "layout_edit.h"
#include "check.h"

int main() {
    using enum TileSize;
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
