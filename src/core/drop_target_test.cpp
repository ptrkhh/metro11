#include "drop_target.h"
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
}
