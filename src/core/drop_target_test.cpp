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

    // two groups: 0-310 and 390-540
    const std::vector<std::vector<TileSize>> two = {{Medium, Medium}, {Medium}};
    CHECK(FindDrop(two, {0, 0}, 4, 350, 350, 75) == (Drop{true, {1, 0}}));       // between them
    CHECK(FindDrop(two, {0, 0}, 4, 325, 325, 75) == (Drop{false, {0, 2}}));      // 15 DIP off the first: still in it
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
}
