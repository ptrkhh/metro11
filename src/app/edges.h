#pragma once
#include <windows.h>

inline constexpr UINT kEdgesRefreshMessage = WM_APP + 3;   // a strip asks the app's window for RefreshEdges

// Touch strips at the left and right edge (spec 9.3) of each touch display while the mode is on: each only while
// Windows' own swipe from that side is off, the left one only where no other monitor lies beyond it. Mouse, touchpad
// and pen pass through. On the first touch display also one along the top, if no monitor lies above it. That one only keeps
// touches from the app: Windows keeps quick swipes from there for itself, so the swipe comes from what the touchscreen
// reports. UI thread only.
void StartEdges(HWND app);
void StopEdges();
void RefreshEdges();            // displays, DPI, touch devices or Windows' edge swipes may have changed: rebuilds the strips if so
void SetSideStripWidth(float dip);   // of the left and the right ones: the tray menu's choice; a new one rebuilds the strips if they're up
void PollEdges(POINT cursor);   // every ~50 ms: a click-through strip comes back once the cursor is 16 DIP away; one near a mouse's drag lets it through
void LoseSwipe();               // a swipe under way ends as if Windows had taken the touch away: instead of PollEdges on the secure desktop
void OnRawTouch(HRAWINPUT input);   // WM_INPUT from a touchscreen: touch is in use, so the strips catch it again; and the swipe from the top
bool Swiping();                 // a finger that came in from an edge is on its way
bool TouchedLately();           // a touchscreen contact within the last half second
void RaiseEdges();              // in their places, above our own windows and any other topmost window; all but the right ones below the switcher, and the sign of an app that wants attention over them
