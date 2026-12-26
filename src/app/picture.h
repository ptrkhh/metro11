#pragma once
#include <windows.h>
#include <dwmapi.h>
#include <functional>

// UI thread only.
class LivePicture {   // of `source`, in `layer`; gone with the object, and with the source's window
public:
    LivePicture(HWND layer, HWND source);
    ~LivePicture();
    LivePicture(const LivePicture&) = delete;
    LivePicture& operator=(const LivePicture&) = delete;
    // Its visible frame fills `px`, in the layer's client pixels, from its top left and never squeezed: what is too high is
    // cut off at the bottom, what is too wide at the right. It covers whatever else the layer shows there.
    void Place(const RECT& px, BYTE opacity = 255);
    SIZE Source() const;   // the visible frame's, in pixels; a minimized window's is that from before. 0 x 0: there is no picture

private:
    HWND layer_, source_;
    int renew_ = 0;   // for so many more frames it takes a new thumbnail: the source was minimized
    HTHUMBNAIL thumbnail_ = nullptr;
};

// Runs `step` once per frame of the display, until it returns false; `ms` is the time since this call. What the compositor
// can't move, live pictures, moves this way. Several can run at once, and a step may call this. Without any it costs nothing.
// False: there is no clock, so it never runs; once it was true, it always is.
bool EveryFrame(std::function<bool(double ms)> step);
// A step runs before input that has come earlier, as posted messages go first. True: there is such input, of a finger, pen or
// mouse, so what is known of those is old.
bool PointerInputWaiting();
