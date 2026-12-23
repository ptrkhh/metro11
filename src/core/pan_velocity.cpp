#include "pan_velocity.h"

namespace {
constexpr uint64_t kWindowMs = 100;
}

void PanVelocity::Add(float x, uint64_t ms) {
    samples_.emplace_back(x, ms);
    while (samples_.size() > 2 && ms - samples_[1].second >= kWindowMs) samples_.erase(samples_.begin());
}

float PanVelocity::Velocity() const {
    if (samples_.size() < 2) return 0;
    const auto& [x1, t1] = samples_.back();
    for (const auto& [x0, t0] : samples_) {
        if (t1 - t0 > kWindowMs) continue;
        return t1 > t0 ? (x1 - x0) / float(t1 - t0) * 1000.0f : 0;
    }
    return 0;
}
