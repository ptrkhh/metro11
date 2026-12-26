#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include "ui.h"

// What is opened from Windows Search with Start closed comes up behind the flip too [U, 2026-12-26]. Start isn't there to
// hide the new window, so a picture of the screen does, taken as Search opens. It is only kept in memory, and goes with
// Search. "Run as administrator" gets no flip [U]. With Start open, start.cpp does it. UI thread only.
void SearchFlipForeground(HWND w);   // the foreground hook's, after Start's: w has the foreground
void EndSearchFlip();                // everything of ours closes, or the user goes to a window: at once, without a flip
// Where the logo is that flips: the middle of `search`, Search's window in pixels, in `layer`'s DIPs. On `mon` in any case,
// as Search can be on another display.
D2D1_RECT_F LogoPlace(const ui::Layer& layer, const RECT& search, const ui::Monitor& mon);
