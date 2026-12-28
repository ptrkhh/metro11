#pragma once
#include <windows.h>
#include <functional>
#include <winrt/Windows.UI.Composition.Interactions.h>
#include "ui.h"

// One page's scroll, sideways, or up and down: a position from 0 to End(), in the page's DIPs, that the compositor moves,
// so no frame is dropped. UI thread only, after ui::Init. Lives as long as the app.
class Scroller {
public:
    explicit Scroller(std::function<void()> moved = nullptr);   // `moved` runs each time Position() has the compositor's news
    Scroller(const Scroller&) = delete;
    Scroller& operator=(const Scroller&) = delete;
    void SetEnd(float end);              // the furthest it scrolls; 0 or less: not at all
    // The visual's Offset.X, or Offset.Y as `channel`, follows the position, but not past its ends, and in whole pixels at
    // `scale`, so text is sharp wherever a scroll rests.
    void Carry(const ui::wuc::Visual& page, float scale, const wchar_t* channel = L"Offset.X") const;

    float Position() const { return position_; }   // the latest the compositor told, kept within the ends
    float End() const;
    ULONGLONG MovedMs() const { return movedMs_; }   // GetTickCount64 when it last moved
    void ScrollHome();                   // to the start, and Position() says so at once
    void ScrollTo(float position);       // at once
    void ScrollStep(float dip);          // by that much, at once, within its ends; 0: it stops exactly where it is
    void ScrollSteadily(float velocity);   // DIP/s, to the end that way
    void ScrollGlide(float position, int ms);   // on the main curve
    void ScrollBy(float velocity);       // DIP/s, with inertia

private:
    struct Owner;
    void Slide(float to, int ms, const ui::wuc::CompositionEasingFunction& curve);
    winrt::Windows::UI::Composition::Interactions::InteractionTracker tracker_{nullptr};
    std::function<void()> moved_;
    float position_ = 0;
    ULONGLONG movedMs_ = 0;
};
