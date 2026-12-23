#pragma once
#include <optional>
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
// FindDrop's answer `drop`, which counts only what is shown, as the place in the layout for MoveTile or
// MoveTileToNewGroup: just before the tile or group it names, or at the end of the group or the layout, so hidden tiles
// keep their place among the others. `shown` has the shown tiles' places in `l`, grouped as FindDrop's `groups`.
// nullopt: nothing changes. It is the tile's own place, or a new group beside its own, where it is alone.
std::optional<Drop> DropInLayout(const StartLayout& l, const std::vector<std::vector<TileRef>>& shown, TileRef dragged, const Drop& drop);
