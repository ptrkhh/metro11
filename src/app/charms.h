#pragma once
#include <windows.h>

// The charms bar (Search, Start, Settings) and the clock box (spec 9.4). UI thread only.
// Win+C: opens the bar on the foreground window's monitor, or closes whatever of ours is open.
void CharmsToggle();
// The bar and the clock box only.
void CloseBar(bool animate);
// Everything of ours that opens from the charms. animate false: at once (mode exit, display change).
void CloseCharms(bool animate);
bool CharmsShowing();
// At mode start: draw once, so the first swipe doesn't wait for fonts and the GPU.
void WarmCharms();
