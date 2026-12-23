#pragma once
#include <vector>
#include "start_layout.h"

// Windows 8.1's Start grid (Microsoft's tile docs): 70/150/310 DIP tiles with 10 DIP gaps, so a unit is 80 DIP.
// Columns are two medium tiles wide; tiles fill them top to bottom in order, first fit; groups sit 80 DIP apart.
inline constexpr float kTileUnit = 80, kTileGap = 10, kGroupGap = 80;

struct TileRect {
    float x = 0, y = 0, w = 0, h = 0;   // DIPs from the tile area's top-left
};
struct GroupRects {
    float x = 0, width = 0;             // the group's left edge and width, DIPs from the tile area's left
    std::vector<TileRect> tiles;        // in the group's order, x already includes the group's x
};

int StartRows(float heightDip);   // medium-tile rows for a screen this tall: min(6, floor((h - 215) / 160)), at least 2
std::vector<GroupRects> PlaceTiles(const std::vector<std::vector<TileSize>>& groups, int rows);
float GridWidth(const std::vector<GroupRects>& groups);   // the right edge of the last non-empty group

enum class Way { Left, Right, Up, Down };
// The arrow keys' next tile: the nearest wholly that way, by the distance along it plus twice the distance across.
// `from` itself if there is none.
int NextTile(const std::vector<TileRect>& tiles, int from, Way way);
