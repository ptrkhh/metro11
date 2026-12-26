#include "search_opening.h"
#include "check.h"

int main() {
    using F = SearchFront;
    using A = SearchAnswer;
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
    {   // a window of no known app: it is shown after a second
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(300, F::Nameless, false) == A::Cover);
        CHECK(s.Look(1299, F::Nameless, false) == A::Cover);
        CHECK(s.Look(1300, F::Nameless, false) == A::End);
    }
    {   // the administrator's question, or the window from before after all
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(150, F::Elsewhere, true) == A::End);
    }
    {   // a slow app: the picture goes after 2 s, and the flip still comes; after 10 s it doesn't
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(1999, F::Hidden, false) == A::Cover);
        CHECK(s.Look(2000, F::Hidden, false) == A::Uncover);
        CHECK(s.Look(4000, F::App, false) == A::Flip);
        CHECK(s.Look(9999, F::Hidden, false) == A::Uncover);
        CHECK(s.Look(10000, F::Hidden, false) == A::End);
    }
    {   // after those 2 s an old window is one that the user went to
        SearchOpening s;
        CHECK(s.Look(0, F::Hidden, false) == A::Cover);
        CHECK(s.Look(2500, F::App, true) == A::End);
    }
}
