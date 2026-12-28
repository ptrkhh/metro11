#pragma once
#include <windows.h>
#include "pixels.h"

// A picture of another app's window, for the flip to it (splash.h). Taken when it is asked for, and never stored.
inline constexpr UINT kWindowPictureMessage = WM_APP + 8;   // one was taken: TakenPicture(wParam) hands it over
struct WindowPicture {
    Pixels pixels;   // opaque
    POINT at{};      // their top-left corner, in pixels from `notify`'s
};
// On a worker thread. `notify` covers a monitor; the picture is what the window's visible frame shows there. A minimized
// window is waited for until it is restored, so ask before restoring it, one on another monitor until it is on `notify`'s, and
// with `maximizing`, any until it is maximized. A picture that takes longer than 400 ms, or can't be taken, never comes: the log
// says why. `id`s are never used twice. UI thread only.
void TakePicture(HWND window, HWND notify, WPARAM id, bool maximizing);
WindowPicture TakenPicture(WPARAM id);   // once; empty if a newer one has been asked for since
