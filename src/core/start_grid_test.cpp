#include "start_grid.h"
#include "check.h"

namespace {
bool At(const TileRect& r, float x, float y, float w, float h) { return r.x == x && r.y == y && r.w == w && r.h == h; }
}

int main() {
    using enum TileSize;
    // rows: Windows 8.1's rule, min(6, floor((height - 215) / 160)), at least 2
    CHECK(StartRows(768) == 3);
    CHECK(StartRows(960) == 4);    // the 2-in-1: 1200 px at 125%
    CHECK(StartRows(1080) == 5);
    CHECK(StartRows(2000) == 6);
    CHECK(StartRows(400) == 2);

    // medium, medium, wide: two across, then the wide below
    auto g = PlaceTiles({{Medium, Medium, Wide}}, 4);
    CHECK(g.size() == 1 && g[0].x == 0 && g[0].width == 310);
    CHECK(At(g[0].tiles[0], 0, 0, 150, 150));
    CHECK(At(g[0].tiles[1], 160, 0, 150, 150));
    CHECK(At(g[0].tiles[2], 0, 160, 310, 150));

    // four smalls fill one medium cell; the next medium goes beside it
    g = PlaceTiles({{Small, Small, Small, Small, Medium}}, 4);
    CHECK(At(g[0].tiles[0], 0, 0, 70, 70));
    CHECK(At(g[0].tiles[1], 80, 0, 70, 70));
    CHECK(At(g[0].tiles[2], 0, 80, 70, 70));
    CHECK(At(g[0].tiles[3], 80, 80, 70, 70));
    CHECK(At(g[0].tiles[4], 160, 0, 150, 150));

    // a full column starts the next one; the group grows by 320 DIP per column
    g = PlaceTiles({{Large, Medium}}, 2);
    CHECK(At(g[0].tiles[0], 0, 0, 310, 310));
    CHECK(At(g[0].tiles[1], 320, 0, 150, 150));
    CHECK(g[0].width == 470);   // a group is as wide as its tiles reach

    // first fit from the top: a medium after a wide fills the gap beside the first medium
    g = PlaceTiles({{Medium, Wide, Medium}}, 3);
    CHECK(At(g[0].tiles[1], 0, 160, 310, 150));
    CHECK(At(g[0].tiles[2], 160, 0, 150, 150));

    // a new column ends the old column's small cell: later tiles never go back to an earlier column
    g = PlaceTiles({{Small, Large, Small}}, 2);
    CHECK(At(g[0].tiles[0], 0, 0, 70, 70));
    CHECK(At(g[0].tiles[1], 320, 0, 310, 310));
    CHECK(At(g[0].tiles[2], 640, 0, 70, 70));
    CHECK(g[0].width == 710);
    // groups sit 80 DIP apart; an empty group takes no room
    g = PlaceTiles({{Medium}, {}, {Wide}}, 4);
    CHECK(g.size() == 3);
    CHECK(g[1].width == 0);
    CHECK(g[2].x == 150 + 80);
    CHECK(GridWidth(g) == 150 + 80 + 310);
    CHECK(GridWidth({}) == 0);

    // the arrow keys: a b / c d, then a wide tile e to the right
    const std::vector<TileRect> tiles = {{0, 0, 150, 150}, {160, 0, 150, 150}, {0, 160, 150, 150}, {160, 160, 150, 150}, {390, 160, 310, 150}};
    CHECK(NextTile(tiles, 0, Way::Right) == 1 && NextTile(tiles, 0, Way::Down) == 2);
    CHECK(NextTile(tiles, 3, Way::Left) == 2 && NextTile(tiles, 3, Way::Up) == 1);
    CHECK(NextTile(tiles, 1, Way::Right) == 4 && NextTile(tiles, 3, Way::Right) == 4);
    CHECK(NextTile(tiles, 4, Way::Left) == 3);
    CHECK(NextTile(tiles, 0, Way::Left) == 0 && NextTile(tiles, 4, Way::Right) == 4);   // none that way
}
