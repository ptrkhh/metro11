#pragma once
#include <string>
#include <string_view>
#include "start_layout.h"

// Changes to Start's layout. A reference that isn't there changes nothing.
void ResizeTile(StartLayout& l, TileRef t, TileSize size);
void UnpinTile(StartLayout& l, TileRef t);                       // a group left empty goes too
// To just before `before` (its tile == that group's count: the end), both numbered as before the move. Returns where
// the tile is now.
TileRef MoveTile(StartLayout& l, TileRef from, TileRef before);
// Into a new, unnamed group just before group `before` (== the group count: last). A tile alone in its group, dropped
// beside that group, changes nothing.
TileRef MoveTileToNewGroup(StartLayout& l, TileRef from, size_t before);
void MoveGroup(StartLayout& l, size_t from, size_t before);      // numbered as before the move
void RenameGroup(StartLayout& l, size_t group, std::wstring name);   // trimmed; at most 64 characters

bool IsPinned(const StartLayout& l, std::wstring_view app);
// A medium tile at the end of the last group if that has no name, else in a new group after it. False, and no change:
// it is pinned already, or the layout is full (kMaxTiles).
bool PinApp(StartLayout& l, std::wstring app);
void UnpinApp(StartLayout& l, std::wstring_view app);   // all its tiles; a group left empty goes too
