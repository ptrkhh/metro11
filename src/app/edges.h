#pragma once
#include <windows.h>

inline constexpr UINT kEdgesRefreshMessage = WM_APP + 3;   // a strip asks the app's window for RefreshEdges

// Right-edge touch strips (spec 9.3) while the mode is on: one per touch display, only while Windows' own right swipe
// is off. Mouse, touchpad and pen pass through. UI thread only.
void StartEdges(HWND app);
void StopEdges();
void RefreshEdges();            // displays, DPI, touch devices or Windows' edge swipes changed
void SetRightStripWidth(float dip);   // the tray menu's choice; rebuilds the strips if they're up
void PollEdges(POINT cursor);   // every ~50 ms: a click-through strip comes back once the cursor is 16 DIP away
void OnRawTouch();              // WM_INPUT from the touchscreen: touch is in use, so the strips catch it again
bool TouchedLately();           // a touchscreen contact within the last half second
void RaiseEdges();              // above our own windows and any other topmost window
