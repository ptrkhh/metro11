#pragma once
#include <windows.h>
#include <vector>
#include "start_view.h"
#include "toast.h"

// The notifications on Start's tiles (spec 9.5): each tile shows its app's in turn with its icon, and how many there are; a small
// one only that. Nothing here for a tile without any: it stays the picture start_view.cpp draws. UI thread only.
void OnNotes();                                     // kNotesMessage, also while Start is closed
void SeeLiveTiles(HWND app, bool seen);             // Start has opened, or closes: only in between are notifications read, and do tiles move
void BuildLiveTiles(const std::vector<TileView>& before);   // for a build, with its TileViews() made: each tile keeps its face and its moment
const std::vector<Note>& TileNotes(int tile);       // of a tile, an index in TileViews(): its app's, newest first. None if it is switched off
// A drawing of the tile, an index in TileViews(), as it is seen, for OpenSplash, which shows only that and nothing that lies on it.
ui::wuc::SpriteVisual FlatTile(int tile);
