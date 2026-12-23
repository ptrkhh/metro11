#include "launch_wait.h"
#include "check.h"

int main() {
    constexpr LaunchAnswer Wait = LaunchAnswer::Wait, Reveal = LaunchAnswer::Reveal;
    const LaunchLook nothing{.flipped = true};
    const LaunchLook unsettled{.flipped = true, .window = true};
    const LaunchLook settled{.flipped = true, .window = true, .settled = true};
    {   // nothing to see: 10 s
        LaunchWait w;
        CHECK(w.Look(500, nothing) == Wait);
        CHECK(w.Look(9999, nothing) == Wait);
        CHECK(w.Look(10000, nothing) == Reveal);
    }
    {   // never before the flip has finished, whatever there is to see; but the limit holds even if the flip never ends
        LaunchWait w;
        CHECK(w.Look(50, {.failed = true}) == Wait);
        CHECK(w.Look(100, {.other = true}) == Wait);
        CHECK(w.Look(150, {.window = true, .settled = true}) == Wait);
        CHECK(w.Look(9999, {.window = true, .settled = true}) == Wait);
        CHECK(w.Look(10000, {}) == Reveal);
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
    {   // it never fills the screen (a fixed-size window, an elevated one): 2 s since it was first seen
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(2999, unsettled) == Wait);
        CHECK(w.Look(3000, unsettled) == Reveal);
    }
    {   // the app's own small splash, then its real window: that one takes over with its 250 ms, also past the 2 s
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(2900, settled) == Wait);
        CHECK(w.Look(3000, settled) == Wait);
        CHECK(w.Look(3149, settled) == Wait);
        CHECK(w.Look(3150, settled) == Reveal);
    }
    {   // settling now and then doesn't hold it: past the 2 s, the first unsettled look ends it
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(2900, settled) == Wait);
        CHECK(w.Look(3000, settled) == Wait);
        CHECK(w.Look(3050, unsettled) == Reveal);
    }
    {   // the 2 s count from the app's first window, not again from a later one
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(1500, nothing) == Wait);
        CHECK(w.Look(2500, unsettled) == Wait);
        CHECK(w.Look(2999, unsettled) == Wait);
        CHECK(w.Look(3000, unsettled) == Reveal);
    }
    {   // between its windows there is nothing to show: the splash stays
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(2000, nothing) == Wait);
        CHECK(w.Look(3500, nothing) == Wait);
        CHECK(w.Look(3550, settled) == Wait);
        CHECK(w.Look(3800, settled) == Reveal);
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
    {   // or never (the app hangs): 2 s
        LaunchWait w;
        CHECK(w.Look(50, {.window = true}) == Wait);
        CHECK(w.Look(2049, unsettled) == Wait);
        CHECK(w.Look(2050, unsettled) == Reveal);
    }
    {   // a settled window that went away starts its 250 ms again
        LaunchWait w;
        CHECK(w.Look(1000, settled) == Wait);
        CHECK(w.Look(1200, nothing) == Wait);
        CHECK(w.Look(1250, settled) == Wait);
        CHECK(w.Look(1500, settled) == Reveal);
    }
}
