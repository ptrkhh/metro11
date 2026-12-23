#pragma once
#include <functional>
#include "start_layout.h"

// Start's layout as it changes (spec 9.5, Customize): start.json, the edits, and the tile's menu that makes them. UI
// thread only.
bool LoadStartLayout();   // mode start. False: there is none, or it was broken and set aside, so the first run's pins are due
void SaveStartLayout();   // as it is; only logs if start.json couldn't be read at the start. ChangeLayout calls it itself
// Changes the layout, saves it, and redraws Start where it is scrolled, if it is open: the tiles slide to their new
// places. Nothing happens if `change` changes nothing. The first change ever keeps start.json as start.json.bak; when
// it can't, the change shows but isn't saved.
void ChangeLayout(const std::function<void(StartLayout&)>& change);
// The menu at a shown tile, an index in TileViews(): its size, "Always open a new window", Unpin from Start.
void OpenTileMenu(int tile, bool keyboard);
