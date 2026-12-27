#pragma once
#include <windows.h>
#include <d2d1.h>

// The running programs' icons (tray_host.h) beside the clock box, or above it, in a box of their own that comes and goes with
// the clock (spec 9.4; icon_box.h has the places). A press on it takes no foreground. UI thread only.
void WarmIcons();   // makes the windows, so the first opening doesn't wait for them
// As of now, fading in, or in place of what is open; there in some 10 ms. clock, right: PlaceIcons', in DIPs from the monitor's top left.
void OpenIcons(HMONITOR monitor, D2D1_RECT_F clock, float right);
void CloseIcons(bool animate);
bool IconsShown();                         // open, and there are some
void IconsChanged();                       // kIconsMessage: open, the box is made anew soon
bool OnIcons(POINT cursor);                // the cursor is on the box
bool IconClicked();                        // one was, since they opened
bool IconsTouched();                       // something is pressed there, or a finger was until just now
// The keyboard, while the bar has it. Left goes to the first icon; right of the last column the charms have it again.
bool IconsKey(WPARAM key, bool repeat);    // WM_KEYDOWN. False: it isn't the icons'
bool IconsMenuKey();                       // the menu key or Shift+F10. False: the keyboard is on no icon
bool IconsFocused();
// Start stays open under a menu of the program whose icon was clicked last (start.cpp), until another program has the foreground.
bool OfClickedProgram(HWND window);
void IconsForeground(HWND window);         // the mode's foreground hook, before Start hears of it
