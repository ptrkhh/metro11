#pragma once
#include <windows.h>

// The right hot corners (spec 9.3) for the mouse, touchpad and pen, while the mode is on. UI thread only.
void PollCorners(POINT cursor);   // every ~50 ms
void ResetCorners();              // the charms opened or closed some other way
