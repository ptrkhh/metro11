#pragma once
#include <windows.h>

inline constexpr UINT kEdgesRefreshMessage = WM_APP + 3;   // a strip asks the app's window for RefreshEdges

// Touch strips at the left and right edge (spec 9.3) of each touch display while the mode is on: each only while
// Windows' own swipe from that side is off, the left one only where no other monitor lies beyond it. Mouse, touchpad
// and pen pass through. UI thread only.
void StartEdges(HWND app);
void StopEdges();
void RefreshEdges();            // displays, DPI, touch devices or Windows' edge swipes may have changed: rebuilds the strips if so
void SetRightStripWidth(float dip);   // the tray menu's choice; a new one rebuilds the strips if they're up
void PollEdges(POINT cursor);   // every ~50 ms: a click-through strip comes back once the cursor is 16 DIP away
void OnRawTouch();              // WM_INPUT from the touchscreen: touch is in use, so the strips catch it again
bool TouchedLately();           // a touchscreen contact within the last half second
void RaiseEdges();              // in their places, above our own windows and any other topmost window; the left ones below the switcher
