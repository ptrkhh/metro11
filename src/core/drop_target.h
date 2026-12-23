#pragma once
#include <vector>
#include "start_layout.h"

struct Drop {
    bool newGroup = false;
    TileRef before;      // MoveTile's `before`; for a new group, before.group is MoveTileToNewGroup's
    bool operator==(const Drop&) const = default;
};
// Where the tile `dragged` goes with the pointer at pointerX and the tile's centre at (x, y), DIPs from the tile area's
// top-left. `groups` are the shown ones as the drag began, none empty; where they were then is what counts, whatever the
// preview has moved since. The pointer picks the group: more than 20 DIP from the nearest one it is a new group, on that
// side of it. Else the place in that group where the tile would land closest to (x, y), found by placing the group with
// the tile in each place, from the group's left edge; of equally close places the earliest. Its own place wins a tie and
// is {false, dragged}.
Drop FindDrop(const std::vector<std::vector<TileSize>>& groups, TileRef dragged, int rows, float pointerX, float x, float y);
