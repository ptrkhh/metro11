#pragma once
#include <windows.h>
#include <d2d1.h>
#include "edge_swipe.h"

// The charms bar (charms_layout.h), and the clock box with the programs' icons (program_icons.h) (spec 9.4). UI thread only.
// Win+C: opens the bar on the foreground window's monitor, or closes whatever of ours is open.
void CharmsToggle();
// Touch, from a right-edge strip: Begin once the swipe engages (false: busy), Track the finger (DIPs from the
// monitor's top left), End on release.
bool CharmsSwipeBegin(HMONITOR monitor);
void CharmsSwipeTrack(D2D1_POINT_2F finger);
void CharmsSwipeEnd(SwipeResult result);
// Mouse, touchpad and pen, from a right corner: the hint (false: busy), then the bar, or gone when the mouse leaves.
bool CharmsHint(HMONITOR monitor);
bool OnCharmsHint(POINT cursor);   // on one of the hint's charms
void CharmsMouseOpen();
void CharmsMouseLeave();        // from the bar the clock and the icons stay a little longer, so that the mouse can get there
void PollCharms(POINT cursor);   // every ~50 ms, before PollEdges and PollCorners: takes them away then
void CharmsForeground(HWND window);   // another window took the foreground (the mode's hook in edges.cpp)
// The bar, the clock box and the icons only.
void CloseBar(bool animate);
// Everything of ours that opens from the charms. animate false: at once (mode exit, display change).
void CloseCharms(bool animate);
bool CharmsShowing();
bool CharmsTakeForeground();   // the open bar, else the pane, takes the foreground. False: Windows refused, or none is open
// At mode start: draw once, so the first swipe doesn't wait for fonts and the GPU.
void WarmCharms();
