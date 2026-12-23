#include "page_swipe.h"
#include <algorithm>

float SwipeShare(float from, float upDip, float height) { return std::clamp(from + upDip / height, 0.0f, 1.0f); }

bool SwipeEndsOnApps(float share, float upVelocity) {
    if (upVelocity >= 500) return true;
    if (upVelocity <= -500) return false;
    return share >= 0.5f;
}
