#pragma once
#include <windows.h>
#include <functional>
#include "drop_place.h"

// Windows has no call that snaps another app's window (spec 9.7), so Windows is asked with Win+Left or Win+Right, as the user
// would press them. Win+Alt+Up is the top half; the bottom is that and then Win+Alt+Down, which would restore a maximized window.
// The keys are only ever sent to that window, while it has the foreground. UI thread only.
bool CanSnap(HWND w);   // resizable, with a maximize box, and no dialog open: that one would get the keys
// Has Windows snap it on its monitor, to Left, Right, Top or Bottom. `done` gets whether it is snapped now, after 2.5 s at the
// latest, and once in any case; before this returns if Windows refuses at once. An administrator's window refuses first of all,
// and stays as it was; one that may not come to the front was asked to maximize before that. If it fails later, the window
// stays maximized, or at the top if that was on its way to the bottom.
// If a maximized app shows there, in front of all others but this one, it makes room first: Windows snaps it to the other half [U]. That
// takes about 0.1 s more, and 0.9 s at the latest, 1.35 s for the bottom half. One that can't be snapped stays where it is, and the
// user isn't told.
// There is a second try, once: if something of Windows' shell, like Snap Assist, takes the foreground, the window is brought back to
// the front, but not while the user holds Win, Ctrl, Alt or Shift; and if nothing comes of the keys, they are sent again. If any
// other window takes it, another program's or one of ours, that is the end.
// The user is told of each of the two kinds of failure once per start of the mode. One at a time: a new one ends the last one, as
// EndSnap does.
// monitor: the one it is on its way to (MoveTo), and it snaps there; null: where it is.
void SnapWindow(HWND w, DropPlace half, HMONITOR monitor, std::function<void(bool)> done);
bool Snapping(HWND w);   // it is on its way to a half, or waits until another one has made room for it
void EndSnap();    // the one under way, if any: no keys are sent any more, and the user isn't told
void StopSnap();   // mode exit: that, and what the user was told may be said again
