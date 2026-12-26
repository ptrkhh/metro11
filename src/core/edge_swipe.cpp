#include "edge_swipe.h"
#include <algorithm>
#include <cmath>

EdgeSwipe::EdgeSwipe(SwipeParams p) : p_(p) {}

void EdgeSwipe::Down(float inwardDip, uint64_t ms) {
    samples_.clear();
    downMs_ = ms;
    maxInward_ = 0;
    engaged_ = false;
    Move(inwardDip, ms);
}

void EdgeSwipe::Move(float inwardDip, uint64_t ms) {
    samples_.push_back({inwardDip, ms});
    maxInward_ = std::max(maxInward_, inwardDip);
    engaged_ = engaged_ || inwardDip >= p_.engageDip;
}

SwipeResult EdgeSwipe::Up(float inwardDip, uint64_t ms) {
    Move(inwardDip, ms);
    if (!engaged_) return ms - downMs_ <= p_.tapMaxMs ? SwipeResult::Tap : SwipeResult::Cancel;
    if (inwardDip <= p_.backDip) return SwipeResult::Back;

    // Release speed: from the oldest sample within the last 50 ms (at worst the Up sample
    // itself) to Up. A zero-length span falls back to the previous sample.
    size_t i = 0;
    while (ms - samples_[i].ms > 50) ++i;
    while (i > 0 && samples_[i].ms == ms) --i;
    const uint64_t spanMs = ms - samples_[i].ms;
    const float speed = spanMs ? (inwardDip - samples_[i].dip) / float(spanMs) : 0.0f;

    return inwardDip >= p_.commitDip || speed >= p_.flickDipPerMs ? SwipeResult::Commit
                                                                  : SwipeResult::Cancel;
}

bool EdgeSwipe::Engaged() const { return engaged_; }
float EdgeSwipe::MaxInward() const { return maxInward_; }

void SwipeReturn::Move(float x, bool paused) {
    x_ = x;
    paused_ = paused;
    max_ = std::max(max_, x);
    turned_ = turned_ || (max_ >= kCardCommitDip && (x <= max_ - 12 || (paused && x < kCardCommitDip)));   // less is a finger that rests
}

float SwipeReturn::Share(float strip) const {
    constexpr float all = SwipeParams{}.backDip;
    return turned_ && !(paused_ && x_ >= kCardCommitDip) ? std::clamp((strip - x_) / (strip - all), 0.0f, 1.0f) : 0;
}

SwipeResult SwipeReturn::Up(SwipeResult result) const {
    return turned_ && x_ < kCardCommitDip && result != SwipeResult::Lost ? SwipeResult::Back : result;
}

void SwipePause::Move(float x, float y, uint64_t ms) {
    constexpr float edge = SwipeParams{}.backDip;
    if (x <= edge || x_ <= edge || std::hypot(x - restX_, y - restY_) > 12) {   // at the edge, or just out of it, it begins anew
        restX_ = x;
        restY_ = y;
        since_ = ms;
    }
    x_ = x;
    y_ = y;
}

bool SwipePause::Look(uint64_t ms, bool inputWaiting) {
    paused_ = paused_ || (!inputWaiting && x_ > SwipeParams{}.backDip && ms - since_ >= 300);
    return paused_;
}
