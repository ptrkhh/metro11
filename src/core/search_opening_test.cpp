#include "search_opening.h"
#include "check.h"
#include "flip_limits.h"

int main() {
    using F = SearchFront;
    using A = SearchAnswer;
    constexpr uint64_t C = kCoverLimitMs, L = kLaunchLimitMs, N = kNamelessLimitMs;
    {   // Search only closes, or a window beside it is tapped: that one is on the screen at once
        CHECK(SearchOpening{}.Look(0, F::Elsewhere, true) == A::End);
        CHECK(SearchOpening{}.Look(0, F::App, true) == A::End);
        CHECK(SearchOpening{}.Look(0, F::Nameless, true) == A::End);   // the taskbar
    }
    {   // an app: hidden, then its window, also one that was open already
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(500, F::Hidden, false) == A::Cover);
        CHECK(s.Look(516, F::App, true) == A::Flip);
    }
    CHECK(SearchOpening{}.Look(0, F::App, false) == A::Flip);   // its window comes first, still hidden (Settings)
    {   // a Store app's frame that has its app a moment later
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(100, F::Nameless, false) == A::Cover);
        CHECK(s.Look(200, F::App, false) == A::Flip);
    }
    {   // a window of no known app: it is shown after the limit
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(300, F::Nameless, false) == A::Cover);
        CHECK(s.Look(299 + N, F::Nameless, false) != A::End);
        CHECK(s.Look(300 + N, F::Nameless, false) == A::End);
    }
    {   // the administrator's question, or the window from before after all
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(150, F::Elsewhere, true) == A::End);
    }
    {   // a slow app: the picture goes, and the flip still comes, until the last limit
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(C - 1, F::Hidden, false) == A::Cover);
        CHECK(s.Look(C, F::Hidden, false) == A::Uncover);
        CHECK(s.Look(L - 1, F::App, false) == A::Flip);
        CHECK(s.Look(L - 1, F::Hidden, false) == A::Uncover);
        CHECK(s.Look(L, F::Hidden, false) == A::End);
    }
    {   // without the picture an old window is one that the user went to
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(C + 500, F::App, true) == A::End);
    }
}
