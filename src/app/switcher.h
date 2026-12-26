#pragma once
#include <windows.h>

// The switcher's strip (spec 9.6): down the left edge a live picture of every open window but the one in front, all of the
// same size, the last used first, and Start at the bottom. Which there are, and in what order, is settled as it opens; what closes goes, what opens
// comes last. UI thread only.
// Nothing if it is open, or no other window is. byMouse: from its corner, which closes it when the cursor leaves it (corners.cpp).
void OpenSwitcher(HMONITOR monitor, bool byMouse = false);
// It comes with a finger that swiped in from the left and turns back (card.cpp): `share` of it shows, 0 to 1. The first call
// settles what is in it, and its windows and pictures follow, a few per frame. If much more or less of it is to show than at the
// last call, it slides there. It has no keyboard, takes no input while none of it shows, and nothing can be chosen,
// until OpenSwitcher, which goes on from there; else EndPeek, once. False: there is nothing to list, or it is open.
bool PeekSwitcher(HMONITOR monitor, float share);
void EndPeek(bool animate);             // the finger has gone without opening it. Nothing if it isn't there that way
// The corner's hint goes too, at once. The strip gives the foreground back if it has it. animate false: it goes at once, also
// when it is sliding out already (mode exit, display change); else it stays while it comes with a finger.
void CloseSwitcher(bool animate);
float SwitcherScale();                  // the size of all this, times Windows' scale: the option "Switcher size"
float SwitcherWidth(HMONITOR monitor);  // the strip's there, in Windows' DIPs
bool SwitcherOpen();                    // not once it is on its way out, nor while it comes with a finger
bool SwitcherDragging();                // a picture is out of its place in it, or on its way back
HWND SwitcherWindow();                  // null unless it is open
// The top-left corner's hint: a live picture of the window that a swipe would bring, if there is one. A click goes there, and
// it shows the next one. False: something else is going on.
bool SwitcherHint(HMONITOR monitor);
void PollSwitcher(POINT cursor);        // every ~50 ms: what the hint shows, and that the taskbar doesn't cover Start's button
void SwitcherForeground(HWND window);   // another window took the foreground (the mode's hook in edges.cpp)
void WarmSwitcher();                    // mode start: its windows, and what it says once per start of the mode it may say again
