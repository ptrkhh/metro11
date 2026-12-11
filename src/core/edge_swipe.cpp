#include "edge_swipe.h"
#include <algorithm>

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
