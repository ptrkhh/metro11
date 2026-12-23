#include "launch_wait.h"

LaunchAnswer LaunchWait::Look(uint64_t nowMs, const LaunchLook& look) {
    if (look.window && !seen_) seen_ = nowMs;
    if (!look.settled) settled_.reset();
    else if (!settled_) settled_ = nowMs;

    if (nowMs >= 10000) return LaunchAnswer::Reveal;   // first, so nothing can keep the splash up
    if (!look.flipped) return LaunchAnswer::Wait;
    const bool ready = settled_ && nowMs - *settled_ >= 250;
    const bool stuck = look.window && !look.settled && nowMs - *seen_ >= 2000;   // e.g. elevated, or a fixed size
    return look.failed || look.other || look.front || ready || stuck ? LaunchAnswer::Reveal : LaunchAnswer::Wait;
}
