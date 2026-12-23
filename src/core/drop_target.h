#pragma once
#include <optional>
#include <utility>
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
struct DragPlaces {
    std::vector<float> groups;                      // each group's left edge
    std::vector<std::pair<float, float>> tiles;     // each tile's place in its group, numbered through all groups as before the drag
};
// How it looks while the tile at `from` is held over `to`. `lefts`: the groups' left edges as the drag began. A group
// keeps its edge unless one before it grew.
DragPlaces PlacesWith(const std::vector<std::vector<TileSize>>& groups, const std::vector<float>& lefts, TileRef from,
                      const Drop& to, int rows);
struct GroupSpan {      // a shown group, as the drag of one began
    size_t group = 0;   // its index in the layout
    float left = 0, right = 0;
};
// Where the group shown[dragged] goes with its centre at x, as MoveGroup's `before`: before the first other shown group
// whose centre is right of x, else to the end of the layout, which has `groups` groups. So groups that don't show keep
// their place among the others. Its own index: nothing changes.
size_t FindGroupDrop(const std::vector<GroupSpan>& shown, size_t dragged, float x, size_t groups);
// FindDrop's answer `drop`, which counts only what is shown, as the place in the layout for MoveTile or
// MoveTileToNewGroup: just before the tile or group it names, or at the end of the group or the layout, so hidden tiles
// keep their place among the others. `shown` has the shown tiles' places in `l`, grouped as FindDrop's `groups`.
// nullopt: nothing changes. It is the tile's own place, or a new group beside its own, where it is alone.
std::optional<Drop> DropInLayout(const StartLayout& l, const std::vector<std::vector<TileRef>>& shown, TileRef dragged, const Drop& drop);
