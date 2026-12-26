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
    // Its visible frame fills `px`, in the layer's client pixels. It covers whatever else the layer shows there.
    void Place(const RECT& px, BYTE opacity = 255);
    SIZE Source() const;   // the visible frame's, in pixels; a minimized window's is that from before. 0 x 0: there is no picture

private:
    HWND layer_, source_;
    bool icon_ = false;   // the source was minimized, or not wholly back yet, when it was last placed
    HTHUMBNAIL thumbnail_ = nullptr;
};

// Runs `step` once per frame of the display, until it returns false; `ms` is the time since this call. What the compositor
// can't move, live pictures, moves this way. Several can run at once, and a step may call this. Without any it costs nothing.
void EveryFrame(std::function<bool(double ms)> step);
