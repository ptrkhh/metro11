#include "launch_wait.h"

LaunchAnswer LaunchWait::Look(uint64_t nowMs, const LaunchLook& look) {
    if (!look.window) seen_.reset();
    else if (!seen_) seen_ = nowMs;
    if (!look.window || !look.settled) settled_.reset();
    else if (!settled_) settled_ = nowMs;

    if (nowMs >= 10000) return LaunchAnswer::Reveal;   // first, so nothing can keep the splash up
    if (!look.flipped) return LaunchAnswer::Wait;
    const bool ready = settled_ && nowMs - *settled_ >= 250;
    const bool stuck = seen_ && nowMs - *seen_ >= 2000;   // e.g. elevated, or the maximizer gave up on it
    return look.failed || look.other || ready || stuck ? LaunchAnswer::Reveal : LaunchAnswer::Wait;
}
