#pragma once
#include <windows.h>
#include <d2d1.h>
#include "drop_place.h"
#include "edge_swipe.h"

// The card: a live picture of a window, over everything, for as long as a finger leads it and until it has landed (spec 9.6).
// No input reaches it. There is one at a time. Places are pixels from the monitor's top left. UI thread only.

// From the left edge: the window used before comes along with the finger, if there is one, and to the front on Commit; Back
// opens the switcher, whose strip comes along, over the card, as the finger turns back to the edge (SwipeReturn). Once the
// finger has paused, the window goes where it is let go: to a half of the screen, or all of it. False: something else is going
// on.
bool CardSwipeBegin(HMONITOR monitor);
void CardSwipeTrack(D2D1_POINT_2F finger);   // DIPs from the monitor's top left
void CardSwipeEnd(SwipeResult result);

// From the top edge: the window where the finger came down shrinks to a card under it, and goes where it is let go: to a half
// of the screen, or all of it. Unless that is a Commit, it goes back where it was, and the window isn't touched. False: there
// is none, or something of ours or a view of Windows' own is open.
bool TopSwipeBegin(HMONITOR monitor, D2D1_POINT_2F down);   // DIPs from the monitor's top left
void TopSwipeTrack(D2D1_POINT_2F finger);
void TopSwipeEnd(SwipeResult result);
// The same with the mouse, by the window's title bar: Windows has just begun to move it, as the app said that its title bar is
// there. That ends, and the card follows the mouse until the button is up, also onto another monitor. It counts from where the
// drag began, whichever way it goes. Nothing happens, so Windows moves it, for a touch, a drag of the window's border and an
// administrator's window.
void TitleDrag(HWND window);

// Any card: Open, then Move as often as needed, the first time for where it begins; then Land or Leave, once.
bool OpenCard(HMONITOR monitor, HWND window);   // instead of the last one. False: there is none, as Windows gives no picture of the window
SIZE CardSize();                 // while a finger leads it: 40% of the monitor's width, in the window's proportions
void MoveCard(const RECT& at);   // it is there with the next frame
// Where the window would go if the pointer let go there, beside a strip so wide (drop_place.h), and until the next call an outline
// marks that part of the screen, under the card and the switcher's strip. Cancel, over the strip: there is none.
DropPlace AimCard(POINT at, LONG strip = 0);
// Its window comes to the front, maximized if it can be (MaximizeAnyway), or snapped to a half, and the card goes there too. It
// is gone once the window is there, 300 ms after this call at the latest. False: Windows refused at once (see GoTo and
// SnapWindow), or `place` is Cancel, and the card is as it was.
bool LandCard(DropPlace place = DropPlace::Full);
void LeaveCard(const RECT& to, int ms);   // slides there and goes
// All of it for a tap, a click or a menu: the window goes to its place, and its picture there from `from`; without a card if
// there is none. False: Windows refused at once (see GoTo and SnapWindow), and no card is left.
bool GoWithCard(HMONITOR monitor, HWND window, const RECT& from, DropPlace place = DropPlace::Full);
bool CardOpen();                 // also while it lands or leaves
void CloseCard();                // at once (mode exit, display change)
void WarmCard();                 // mode start: its window, which would take too long under a finger
