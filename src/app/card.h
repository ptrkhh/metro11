#pragma once
#include <windows.h>
#include <d2d1.h>
#include "edge_swipe.h"

// The card: a live picture of a window, over everything, for as long as a finger leads it and until it has landed (spec 9.6).
// No input reaches it. There is one at a time. Places are pixels from the monitor's top left. UI thread only.

// From the left edge: the window used before comes along with the finger, if there is one, and to the front on Commit; Back
// opens the switcher. False: something else is going on.
bool CardSwipeBegin(HMONITOR monitor);
void CardSwipeTrack(D2D1_POINT_2F finger);   // DIPs from the monitor's top left
void CardSwipeEnd(SwipeResult result);

// Any card: Open, then Move as often as needed, the first time for where it begins; then Land or Leave, once.
bool OpenCard(HMONITOR monitor, HWND window);   // instead of the last one. False: there is none, as Windows gives no picture of the window
SIZE CardSize();                 // while a finger leads it: 40% of the monitor's width, in the window's proportions
void MoveCard(const RECT& at);   // it is there with the next frame
// Its window comes to the front (GoTo), and the card grows to where that is; it goes once the window is there, 300 ms after
// this call at the latest. False: Windows refused (see GoTo), and the card is as it was.
bool LandCard();
void LeaveCard(const RECT& to, int ms);   // slides there and goes
// All of it for a tap or a click: the window comes to the front, its picture growing from `from`; without a card if there is
// none. False: Windows refused, and all is as it was.
bool GoWithCard(HMONITOR monitor, HWND window, const RECT& from);
bool CardOpen();                 // also while it lands or leaves
void CloseCard();                // at once (mode exit, display change)
void WarmCard();                 // mode start: its window, which would take too long under a finger
