#pragma once
#include <functional>
#include "start_layout.h"
#include "ui.h"

// Start's layout as it changes (spec 9.5, Customize): start.json, the edits, and what makes them: a tile's or group's menu,
// and dragging one. UI thread only.
bool LoadStartLayout();   // mode start. False: there is none, or it was broken and set aside, so the first run's pins are due
// As it is. False, and logged: start.json couldn't be read at the start, or can't be saved now. ChangeLayout calls it itself.
bool SaveStartLayout();
// Changes the layout, saves it, and redraws Start where it is scrolled, if it is open: the tiles slide from where they
// are, also in the middle of a slide, to their new places. Nothing happens if `change` changes nothing. The first change
// ever keeps start.json as start.json.bak; when it can't, the change shows but isn't saved. The first change since the mode
// started that isn't saved, for whatever reason, shows a notice.
// `change` can run a second time, on a copy, to tell which tile went where. Only the first run's layout counts; if the
// second one's has another shape (the first moved a whole new layout in, say), the tiles appear without sliding.
void ChangeLayout(const std::function<void(StartLayout&)>& change);
// An import: `layout` instead of the one there is. start.json is copied over start.json.bak, `layout` is saved, and only
// then Start has it, and shows it if it is open. False: start.json couldn't be read at the start, or copied or saved
// over now, and the layout is as it was.
bool ReplaceLayout(StartLayout layout);
// The menu at a shown tile, an index in TileViews(): its app's notifications (as they are now: what comes later isn't in it),
// "Open new window" unless the tile always does, "Clear notifications", "Turn live tile off", its size, "Always open a new window", the items about its app that All Apps' menu
// has too, Unpin from Start.
void OpenTileMenu(int tile, bool keyboard);
// The menu at a shown group, an index in GroupViews(): "Name group", which opens a box over its name's line (name_box.h).
void OpenGroupMenu(int group);

// The menu at an app's row, an index in AppRowViews(): Open new window, Pin to Start or Unpin from Start (all its tiles), Uninstall, and for a
// program Open file location and Run as administrator. It stays about that app, also when a new app list moves the rows.
void OpenAppMenu(int row, bool keyboard);

// Dragging a shown tile, an index in TileViews(), or in the zoomed-out view a group, an index in GroupViews(). start.cpp
// has the pointer; its positions are Start DIPs. `grabbed` is the point that stays under it, on the tile or group as it is
// on the screen now.
void BeginDrag(int tile, D2D1_POINT_2F grabbed, D2D1_POINT_2F pointer);
void BeginGroupDrag(int group, D2D1_POINT_2F grabbed, D2D1_POINT_2F pointer);
bool Dragging();
void DragTo(D2D1_POINT_2F pointer);
void DragTick();   // often, while Dragging(): the tiles may move under a pointer that rests
void DropDragged(D2D1_POINT_2F pointer);   // let go there: it settles where it showed, and the change is saved
void EndDrag();    // every other way out: it and the others go back, nothing is saved. Nothing without a drag
