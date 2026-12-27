#include "check.h"
#include "foreground_news.h"

int main() {
    {   // the event comes at once: it is the news, and the poll has none
        ForegroundNews n{1};
        CHECK(!n.Poll(1) && !n.Poll(1));   // was there from the start
        CHECK(n.Event(2, 2));
        CHECK(!n.Poll(2) && !n.Poll(2));
        CHECK(n.Event(1, 1) && n.Event(2, 2) && n.Event(2, 2));
    }
    {   // it is on its way as the poll looks: one look isn't enough
        ForegroundNews n{1};
        CHECK(!n.Poll(2));
        CHECK(n.Event(2, 2));
        CHECK(!n.Poll(2) && !n.Poll(2));
    }
    {   // it comes late, when another window is in front already: the second look tells, the event doesn't
        ForegroundNews n{1};
        CHECK(!n.Poll(2) && n.Poll(2));
        CHECK(!n.Poll(2));   // once
        CHECK(n.Event(3, 3));
        CHECK(!n.Event(2, 3));
        CHECK(!n.Poll(3) && !n.Poll(3));
        CHECK(n.Event(2, 2));   // the next one is news again
    }
    {   // it comes late, but with its window still in front: told already
        ForegroundNews n{1};
        CHECK(!n.Poll(2) && n.Poll(2) && !n.Event(2, 2) && n.Event(2, 2));
    }
    {   // late, and the poll never told of it: it was in front for too short, or another one came after it
        ForegroundNews n{1};
        CHECK(!n.Poll(2) && n.Event(3, 3) && !n.Event(2, 3));
        CHECK(!n.Poll(3) && !n.Poll(3));   // and what is in front stays told
        CHECK(!n.Poll(4) && n.Poll(4) && !n.Poll(5) && n.Poll(5) && n.Event(6, 6) && !n.Event(4, 6) && !n.Event(5, 6));
        CHECK(n.Event(4, 4));
    }
    {   // two that come at once, each told of when the second is in front already: both are news, in order
        ForegroundNews n{1};
        CHECK(n.Event(2, 3) && n.Event(3, 3) && !n.Poll(3) && !n.Poll(3));
    }
    {   // it never comes: the window's next one is news all the same
        ForegroundNews n{1};
        CHECK(!n.Poll(2) && n.Poll(2) && n.Event(1, 1) && n.Event(2, 2));
    }
    {   // nothing in front for a moment, or a different window each time: no news
        ForegroundNews n{1};
        CHECK(!n.Poll(0) && !n.Poll(0) && !n.Poll(2) && !n.Poll(0) && !n.Poll(2) && !n.Poll(3));
        CHECK(n.Poll(3));
    }
}
