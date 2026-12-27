#include "check.h"
#include "foreground_news.h"

int main() {
    {   // the event comes at once: it is the news, and the poll has none
        ForegroundNews n{1};
        CHECK(!n.Poll(1) && !n.Poll(1));   // was there from the start
        CHECK(n.Event(2));
        CHECK(!n.Poll(2) && !n.Poll(2));
        CHECK(n.Event(1) && n.Event(2) && n.Event(2));
    }
    {   // it is on its way as the poll looks: one look isn't enough
        ForegroundNews n{1};
        CHECK(!n.Poll(2));
        CHECK(n.Event(2));
        CHECK(!n.Poll(2) && !n.Poll(2));
    }
    {   // it comes late, when another window is in front already: the second look tells, the event doesn't
        ForegroundNews n{1};
        CHECK(!n.Poll(2) && n.Poll(2));
        CHECK(!n.Poll(2));   // once
        CHECK(n.Event(3));
        CHECK(!n.Event(2));
        CHECK(!n.Poll(3) && !n.Poll(3));
        CHECK(n.Event(2));   // the next one is news again
    }
    {   // it never comes; the window's next one is taken for it, and the poll tells
        ForegroundNews n{1};
        CHECK(!n.Poll(2) && n.Poll(2));
        CHECK(n.Event(1));
        CHECK(!n.Event(2));
        CHECK(!n.Poll(2) && n.Poll(2));
    }
    {   // nothing in front for a moment, or a different window each time: no news
        ForegroundNews n{1};
        CHECK(!n.Poll(0) && !n.Poll(0) && !n.Poll(2) && !n.Poll(0) && !n.Poll(2) && !n.Poll(3));
        CHECK(n.Poll(3));
    }
}
