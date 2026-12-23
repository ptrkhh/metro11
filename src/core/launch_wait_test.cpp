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
    {   // never settled: 2 s since it was first seen
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(2999, unsettled) == Wait);
        CHECK(w.Look(3000, unsettled) == Reveal);
    }
    {   // nor does settling now and then hold it longer
        LaunchWait w;
        CHECK(w.Look(1000, unsettled) == Wait);
        CHECK(w.Look(2000, settled) == Wait);
        CHECK(w.Look(2100, unsettled) == Wait);
        CHECK(w.Look(2900, settled) == Wait);
        CHECK(w.Look(3000, settled) == Reveal);
    }
    {   // the window went away (the app's own splash, say): both times start again with the next one
        LaunchWait w;
        CHECK(w.Look(1000, settled) == Wait);
        CHECK(w.Look(1200, nothing) == Wait);
        CHECK(w.Look(1300, settled) == Wait);
        CHECK(w.Look(1500, unsettled) == Wait);
        CHECK(w.Look(3299, unsettled) == Wait);
        CHECK(w.Look(3300, unsettled) == Reveal);
    }
}
