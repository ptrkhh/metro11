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
    {   // a finger that rests has paused after 300 ms, and that stays so
        SwipePause p; p.Move(200, 400, 1000);
        CHECK(!p.Look(1290, false));
        p.Move(205, 408, 1295);   // 9 DIP away is still the same place
        CHECK(p.Look(1300, false));
        p.Move(900, 400, 1310);
        CHECK(p.Look(1311, false) && p.Paused());
    }
    {   // one that moves on, along the edge too, hasn't
        SwipePause p; p.Move(200, 400, 1000); p.Move(200, 413, 1200);
        CHECK(!p.Look(1400, false));
        CHECK(p.Look(1500, false));
    }
    {   // resting at the edge before the swipe is no pause, however long
        SwipePause p; p.Move(15, 400, 1000);
        CHECK(!p.Look(3000, false));
        p.Move(26, 400, 3010);   // only 11 DIP on
        CHECK(!p.Look(3011, false));
        p.Move(300, 400, 3100);
        CHECK(!p.Look(3390, false));
        CHECK(p.Look(3400, false));
    }
    {   // the UI thread stalled: the finger may have moved on, and what it did is still waiting
        SwipePause p; p.Move(200, 400, 1000);
        CHECK(!p.Look(1600, true));
        p.Move(700, 400, 1600);
        CHECK(!p.Look(1601, false));
    }
}
