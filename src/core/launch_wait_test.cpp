#include "launch_wait.h"
#include "check.h"
#include "flip_limits.h"

int main() {
    constexpr uint64_t C = kCoverLimitMs, L = kLaunchLimitMs;
    constexpr LaunchAnswer Wait = LaunchAnswer::Wait, Reveal = LaunchAnswer::Reveal;
    const LaunchLook nothing{.flipped = true};
    const LaunchLook unsettled{.flipped = true, .window = true};
    const LaunchLook settled{.flipped = true, .window = true, .settled = true};
    {   // nothing to see: the limit
        LaunchWait w;
        CHECK(w.Look(500, nothing) == Wait);
        CHECK(w.Look(L - 1, nothing) == Wait);
        CHECK(w.Look(L, nothing) == Reveal);
    }
    {   // never before the flip has finished, whatever there is to see; but the limit holds even if the flip never ends
        LaunchWait w;
        CHECK(w.Look(50, {.failed = true}) == Wait);
        CHECK(w.Look(100, {.other = true}) == Wait);
        CHECK(w.Look(150, {.window = true, .settled = true}) == Wait);
        CHECK(w.Look(L - 1, {.window = true, .settled = true}) == Wait);
        CHECK(w.Look(L, {}) == Reveal);
    }
    {   // a failure, or another program in front, once the flip has finished: at once, also with the window unsettled
        CHECK(LaunchWait{}.Look(500, {.flipped = true, .failed = true}) == Reveal);
        CHECK(LaunchWait{}.Look(500, {.flipped = true, .other = true}) == Reveal);
        CHECK(LaunchWait{}.Look(500, {.flipped = true, .other = true, .window = true}) == Reveal);
    }
    {   // another program that was only in front during the flip doesn't count
        LaunchWait w;
        CHECK(w.Look(200, {.other = true}) == Wait);
        CHECK(w.Look(550, nothing) == Wait);
    }
    {   // the window: settled for 250 ms
        LaunchWait w;
        CHECK(w.Look(1000, settled) == Wait);
        CHECK(w.Look(1249, settled) == Wait);
        CHECK(w.Look(1250, settled) == Reveal);
    }
    {   // in a row: becoming unsettled starts the settled time again
        LaunchWait w;
        CHECK(w.Look(1000, settled) == Wait);
        CHECK(w.Look(1200, unsettled) == Wait);
        CHECK(w.Look(1250, settled) == Wait);
        CHECK(w.Look(1450, settled) == Wait);
        CHECK(w.Look(1500, settled) == Reveal);
    }
    {   // the settled time also runs during the flip
        LaunchWait w;
        CHECK(w.Look(200, {.window = true, .settled = true}) == Wait);
        CHECK(w.Look(450, {.window = true, .settled = true}) == Wait);
        CHECK(w.Look(500, settled) == Reveal);
    }
    {   // it never fills the screen (a fixed-size window, an elevated one): the limit counts from when it was first seen
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(C + 999, unsettled) == Wait);
        CHECK(w.Look(C + 1000, unsettled) == Reveal);
    }
    {   // the app's own small splash, then its real window: that one takes over with its 250 ms, also past the limit
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(C + 900, settled) == Wait);
        CHECK(w.Look(C + 1000, settled) == Wait);
        CHECK(w.Look(C + 1149, settled) == Wait);
        CHECK(w.Look(C + 1150, settled) == Reveal);
    }
    {   // settling now and then doesn't hold it: past the limit, the first unsettled look ends it
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(C + 900, settled) == Wait);
        CHECK(w.Look(C + 1000, settled) == Wait);
        CHECK(w.Look(C + 1050, unsettled) == Reveal);
    }
    {   // the limit counts from the app's first window, not again from a later one
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(1500, nothing) == Wait);
        CHECK(w.Look(C + 500, unsettled) == Wait);
        CHECK(w.Look(C + 999, unsettled) == Wait);
        CHECK(w.Look(C + 1000, unsettled) == Reveal);
    }
    {   // between its windows there is nothing to show: the splash stays
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(C, nothing) == Wait);
        CHECK(w.Look(C + 1500, nothing) == Wait);
        CHECK(w.Look(C + 1550, settled) == Wait);
        CHECK(w.Look(C + 1800, settled) == Reveal);
    }
    {   // the app was open already: once the flip has finished and its window is in front, whether it fills the screen or not
        LaunchWait w;
        CHECK(w.Look(100, {.window = true, .front = true}) == Wait);
        CHECK(w.Look(499, {.window = true, .front = true}) == Wait);
        CHECK(w.Look(500, {.flipped = true, .window = true, .front = true}) == Reveal);
    }
    {   // its window comes to the front after the flip
        LaunchWait w;
        CHECK(w.Look(500, unsettled) == Wait);
        CHECK(w.Look(700, {.flipped = true, .window = true, .front = true}) == Reveal);
    }
    {   // or never (the app hangs): the limit
        LaunchWait w;
        CHECK(w.Look(50, {.window = true}) == Wait);
        CHECK(w.Look(C + 49, unsettled) == Wait);
        CHECK(w.Look(C + 50, unsettled) == Reveal);
    }
    {   // a settled window that went away starts its 250 ms again
        LaunchWait w;
        CHECK(w.Look(1000, settled) == Wait);
        CHECK(w.Look(1200, nothing) == Wait);
        CHECK(w.Look(1250, settled) == Wait);
        CHECK(w.Look(1500, settled) == Reveal);
    }
}
