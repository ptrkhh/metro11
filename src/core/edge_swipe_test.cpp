#include "check.h"
#include "edge_swipe.h"

int main() {
    {   // a tap at the edge stays a tap
        EdgeSwipe s; s.Down(1, 0);
        CHECK(s.Up(3, 120) == SwipeResult::Tap);
        CHECK(!s.Engaged());
    }
    {   // a slow drag past the commit distance commits
        EdgeSwipe s; s.Down(0, 0); s.Move(50, 100); s.Move(130, 400);
        CHECK(s.Up(130, 500) == SwipeResult::Commit);
    }
    {   // a short fast flick commits
        EdgeSwipe s; s.Down(0, 0); s.Move(20, 10); s.Move(60, 40);
        CHECK(s.Up(70, 50) == SwipeResult::Commit);
    }
    {   // in, then back out to the edge
        EdgeSwipe s; s.Down(0, 0); s.Move(80, 200); s.Move(10, 400);
        CHECK(s.Up(5, 450) == SwipeResult::Back);
        CHECK(s.MaxInward() == 80);
    }
    {   // engaged, then released short and slow: cancel
        EdgeSwipe s; s.Down(0, 0); s.Move(40, 300);
        CHECK(s.Up(40, 600) == SwipeResult::Cancel);
    }
    {   // a drag along the edge (a scrollbar) never engages   [Review Focus 5]
        EdgeSwipe s; s.Down(2, 0); s.Move(3, 150);
        CHECK(s.Up(3, 400) == SwipeResult::Cancel);
        CHECK(!s.Engaged());
    }
}
