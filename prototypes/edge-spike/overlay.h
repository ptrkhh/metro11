#pragma once
#include <windows.h>
#include <unknwn.h>   // before C++/WinRT, so it can use classic COM interfaces
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.h>
#include "swipe.h"

// Needs a DispatcherQueue on the calling thread (created in main).
class Overlay {
public:
    Overlay();
    void Begin(Edge e, const RECT& monitor, UINT dpi);   // place on the monitor, show without activating
    void Track(float fingerXDip, float fingerYDip);      // monitor-relative DIPs; sets the visual directly
    void End(bool commit);                               // animate to rest, then hide

private:
    HWND hwnd_ = nullptr;
    winrt::Windows::UI::Composition::Compositor compositor_{nullptr};
    winrt::Windows::UI::Composition::Desktop::DesktopWindowTarget target_{nullptr};
    winrt::Windows::UI::Composition::ContainerVisual root_{nullptr};
    winrt::Windows::UI::Composition::SpriteVisual card_{nullptr};
    Edge edge_ = Edge::Right;
    float monW_ = 0, monH_ = 0;
    unsigned generation_ = 0;   // so an old End's animation can't hide a newer gesture's overlay
};
