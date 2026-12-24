#include "glide.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float kSlowS = 0.325f;   // the speed falls to 1/e in this many seconds; to be tuned on the device

float SpeedLeft(float ms) { return std::exp(-ms / 1000 / kSlowS); }   // of the speed it was let go with
}

float GlideAt(float from, float velocity, float ms, float end) {
    return std::clamp(from + velocity * kSlowS * (1 - SpeedLeft(ms)), 0.0f, end);
}

bool GlideOver(float velocity, float ms) { return std::abs(velocity) * SpeedLeft(ms) < 5; }
