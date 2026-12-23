#pragma once
#include <functional>
#include "start_layout.h"
#include "ui.h"

// Start's layout as it changes (spec 9.5, Customize): start.json, the edits, and what makes them: the tile's menu and
// dragging a tile. UI thread only.
bool LoadStartLayout();   // mode start. False: there is none, or it was broken and set aside, so the first run's pins are due
void SaveStartLayout();   // as it is; only logs if start.json couldn't be read at the start. ChangeLayout calls it itself
// Changes the layout, saves it, and redraws Start where it is scrolled, if it is open: the tiles slide from where they
// are, also in the middle of a slide, to their new places. Nothing happens if `change` changes nothing. `change` runs
// twice, so it does nothing but edit the layout it is given. The first change ever keeps start.json as start.json.bak;
// when it can't, the change shows but isn't saved.
void ChangeLayout(const std::function<void(StartLayout&)>& change);
// The menu at a shown tile, an index in TileViews(): its size, "Always open a new window", Unpin from Start.
void OpenTileMenu(int tile, bool keyboard);

// Dragging a shown tile, an index in TileViews(). start.cpp has the pointer; its positions are Start DIPs.
// `grabbed` is the point of the tile that stays under it, with the tiles scrolled to the start.
void BeginDrag(int tile, D2D1_POINT_2F grabbed, D2D1_POINT_2F pointer);
bool Dragging();
void DragTo(D2D1_POINT_2F pointer);
void DragTick();   // often, while Dragging(): the tiles may move under a pointer that rests
void DropTile(D2D1_POINT_2F pointer);   // let go there: the tile settles where it showed, and the change is saved
void EndDrag();    // every other way out: the tile and the others go back, nothing is saved. Nothing without a drag
