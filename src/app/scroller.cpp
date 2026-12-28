#include "scroller.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace wuc = winrt::Windows::UI::Composition;
namespace wuci = winrt::Windows::UI::Composition::Interactions;

struct Scroller::Owner : winrt::implements<Owner, wuci::IInteractionTrackerOwner> {
    explicit Owner(Scroller& s) : scroller(s) {}
    void CustomAnimationStateEntered(const wuci::InteractionTracker&, const wuci::InteractionTrackerCustomAnimationStateEnteredArgs&) {}
    void IdleStateEntered(const wuci::InteractionTracker&, const wuci::InteractionTrackerIdleStateEnteredArgs&) {}
    void InertiaStateEntered(const wuci::InteractionTracker&, const wuci::InteractionTrackerInertiaStateEnteredArgs&) {}
    void InteractingStateEntered(const wuci::InteractionTracker&, const wuci::InteractionTrackerInteractingStateEnteredArgs&) {}
    void RequestIgnored(const wuci::InteractionTracker&, const wuci::InteractionTrackerRequestIgnoredArgs&) {}
    void ValuesChanged(const wuci::InteractionTracker& tracker, const wuci::InteractionTrackerValuesChangedArgs& args) {
        // A flick carries the tracker past an end (74 DIP at 2000 DIP/s) and back; the page stops at the end instead.
        const float x = std::clamp(args.Position().x, 0.0f, tracker.MaxPosition().x);
        if (std::abs(x - scroller.position_) > 0.2f) scroller.movedMs_ = GetTickCount64();   // it settles back at an end by 0.1 DIP
        scroller.position_ = x;
        if (scroller.moved_) scroller.moved_();
    }
    Scroller& scroller;
};

Scroller::Scroller(std::function<void()> moved) : moved_(std::move(moved)) {
    tracker_ = wuci::InteractionTracker::CreateWithOwner(ui::Compositor(), winrt::make<Owner>(*this));
    tracker_.MinPosition({0, 0, 0});
    tracker_.MaxPosition({0, 0, 0});
}

void Scroller::SetEnd(float end) { tracker_.MaxPosition({std::max(0.0f, end), 0, 0}); }

void Scroller::Carry(const wuc::Visual& page, float scale, const wchar_t* channel) const {   // the tracker's own is X either way
    const auto follow = ui::Compositor().CreateExpressionAnimation(
        L"-Round(Clamp(tracker.Position.X, tracker.MinPosition.X, tracker.MaxPosition.X) * scale) / scale");
    follow.SetReferenceParameter(L"tracker", tracker_);
    follow.SetScalarParameter(L"scale", scale);
    page.StartAnimation(channel, follow);
}

float Scroller::End() const { return tracker_.MaxPosition().x; }

void Scroller::ScrollHome() {
    tracker_.TryUpdatePosition({0, 0, 0});
    position_ = 0;
}

void Scroller::ScrollTo(float position) { tracker_.TryUpdatePosition({position, 0, 0}); }
void Scroller::ScrollStep(float dip) { tracker_.TryUpdatePositionBy({dip, 0, 0}); }
void Scroller::ScrollSteadily(float velocity) {
    const float to = velocity < 0 ? 0 : End();
    const int ms = int(std::abs(to - position_) / std::abs(velocity) * 1000);
    if (ms >= 1) Slide(to, ms, ui::Compositor().CreateLinearEasingFunction());   // else there already
}
void Scroller::ScrollGlide(float position, int ms) { Slide(position, ms, ui::MainCurve()); }
void Scroller::ScrollBy(float velocity) { tracker_.TryUpdatePositionWithAdditionalVelocity({velocity, 0, 0}); }

void Scroller::Slide(float to, int ms, const wuc::CompositionEasingFunction& curve) {
    const auto a = ui::Compositor().CreateVector3KeyFrameAnimation();
    a.InsertKeyFrame(1, {to, 0, 0}, curve);
    a.Duration(std::chrono::milliseconds(ms));
    tracker_.TryUpdatePositionWithAnimation(a);
}
