#pragma once
#include <windows.h>
#include <vector>
#include "recent_windows.h"

// The windows the user can switch to, and which of them was in front when (spec 9.6). Nothing here waits for another app.
// UI thread only.
bool OnScreen(HWND w);    // visible, also if minimized, and not cloaked: on this desktop, and ready
bool Candidate(HWND w);   // a window the user could switch to, which may have no title yet
// As Alt+Tab: on this desktop, minimized ones too, in Z order. Not ours
std::vector<HWND> SwitchableWindows();
HWND SwitchableOf(HWND w);   // the one that w belongs to: w itself, or the window of a dialog. Null: none
// The one in front: the foreground window's. If that belongs to none (the taskbar, Search), the topmost that isn't minimized
// or always on top. With Start open there is none
HWND WindowInFront();
std::vector<HWND> OutOfSight();   // SwitchableWindows without the snapped ones in sight beside the one in front
// It belongs to no window the user can switch to, and isn't the desktop or the taskbar: a view of Windows' own (Search, Task
// View, Snap Assist, the snipping overlay), a window of ours, or another program's without a title or a place in Alt+Tab.
bool IsView(HWND w);
bool WindowsViewAt(POINT at);     // one of Windows' own is in front there. `at` is on the screen
bool HasPicture(HWND w);          // some programs have a window with a title but of size 0: there is nothing to show of it
RECT VisibleFrame(HWND w);        // on the screen: GetWindowRect has invisible borders, and sticks out of it when maximized

RecentWindows& Recent();          // of windows as numbers, fed with SeeForeground
void SeeForeground(HWND w);       // the foreground hook's: w has come to the front
HWND PreviousWindow();            // what a swipe brings now. Null: there is no other window

// Windows is asked to move it to that monitor: maximized, or about to be, it is so there, a minimized one comes back there, any other keeps its
// size if there is room. False: it is there already, fills the screen without being maximized (a video, a game), or Windows refused.
bool MoveTo(HWND w, HMONITOR monitor);
HWND OpenDialog(HWND w);          // the dialog that is open over it and gets its input. Null: none
// How every tap, key and gesture brings a window forward: restored if it is minimized, or its dialog if one is open. Start
// closes. restore false: its caller has asked Windows to maximize it, which brings a minimized one back in the same step; asked
// after this, it would take the foreground from a dialog. False: Windows refused. Then only the window's size may have changed.
bool GoTo(HWND w, bool restore = true);
