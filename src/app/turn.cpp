#include "turn.h"
#include <cmath>
#include <iterator>
#include "motion.h"

namespace {
// Out is Share plus what is left of the last runs. A run moves Share to its end at once and adds the difference, which then
// runs out on the main curve. So nothing jumps, whatever is still running.
constexpr const wchar_t* kRests[] = {L"A", L"B", L"C", L"D"};

float MainCurveAt(float t) {   // how far the main curve is at the time t, both 0 to 1: the compositor doesn't tell
    const auto bezier = [](float a, float b, float s) { return 3 * (1 - s) * (1 - s) * s * a + 3 * (1 - s) * s * s * b + s * s * s; };
    float low = 0, high = 1;
    for (int i = 0; i < 16; ++i) {
        const float s = (low + high) / 2;
        (bezier(motion::kEaseX1, motion::kEaseX2, s) < t ? low : high) = s;
    }
    return bezier(motion::kEaseY1, motion::kEaseY2, low);
}
}   // namespace

float Turn::Rest::Left() const {
    const float t = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - start).count() / float(ms);
    return from && t < 1 ? from * (1 - MainCurveAt(t)) : 0;
}

float Turn::Left() const {
    float left = 0;
    for (const Rest& r : rests_) left += r.Left();
    return std::abs(left);
}

Turn::Turn() {
    const auto c = ui::Compositor();
    motion_ = c.CreatePropertySet();
    for (const wchar_t* s : {L"Share", L"A", L"B", L"C", L"D", kProperty}) motion_.InsertScalar(s, 0);
    const auto out = c.CreateExpressionAnimation(L"Clamp(m.Share + m.A + m.B + m.C + m.D, 0, 1)");
    out.SetReferenceParameter(L"m", motion_);
    motion_.StartAnimation(kProperty, out);
}

void Turn::Follow(float share) {
    share_ = share;
    motion_.InsertScalar(L"Share", share - held_);
}

void Turn::Hold() {
    if (!Moving()) return;
    for (size_t i = 0; i < std::size(kRests); ++i) {
        rests_[i].from = rests_[i].Left();
        if (!rests_[i].from) continue;   // over, or its last bit runs out by itself
        motion_.StopAnimation(kRests[i]);   // it keeps the value it has in that frame
        held_ += rests_[i].from;
    }
    share_ += held_;
    stopped_ = true;
    endMs_ = 0;
}

void Turn::To(bool out, int ms) {
    const float end = out ? 1.0f : 0.0f, rest = share_ - held_ - end;
    if (rest == 0 && !stopped_) return;
    const auto now = std::chrono::steady_clock::now();
    // ponytail: a fifth run before the first one's end cuts that one's last bit off
    const size_t next = next_++ % std::size(kRests);
    if (stopped_) {
        const auto run = ui::Compositor().CreateScalarKeyFrameAnimation();   // from the value it was stopped at
        run.InsertKeyFrame(1, 0, ui::MainCurve());
        run.Duration(std::chrono::milliseconds(ms));
        for (size_t i = 0; i < std::size(kRests); ++i) {
            if (i == next || !rests_[i].from) continue;
            motion_.StartAnimation(kRests[i], run);
            rests_[i] = {rests_[i].from, ms, now};
        }
    }
    const wchar_t* name = kRests[next];
    motion_.StopAnimation(name);
    motion_.InsertScalar(name, rest);   // for a frame drawn before the animation starts
    ui::Animate(motion_, name, rest, 0, 0, ms);
    rests_[next] = {rest, ms, now};
    stopped_ = false;
    held_ = 0;
    Follow(end);
    endMs_ = GetTickCount64() + ULONGLONG(ms);
}

void Turn::Reset() {
    for (const wchar_t* name : kRests) {
        motion_.StopAnimation(name);
        motion_.InsertScalar(name, 0);
    }
    for (Rest& r : rests_) r = {};
    stopped_ = false;
    held_ = 0;
    Follow(0);
    endMs_ = 0;
}
