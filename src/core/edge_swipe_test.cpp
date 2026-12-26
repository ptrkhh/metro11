#include "check.h"
#include "edge_swipe.h"
#include <cmath>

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
    {   // the strip comes as the finger turns back: none of it at its own width from the edge, all of it at 24 DIP
        SwipeReturn r;
        for (const float x : {12.0f, 100.0f, 300.0f, 289.0f}) r.Move(x, false);   // 11 DIP back is no turn yet
        CHECK(!r.Turned() && r.Share(172) == 0);
        const struct { float x, share; } list[] = {{288, 0}, {172, 0}, {135, 0.25f}, {98, 0.5f}, {24, 1}, {0, 1}, {61, 0.75f}, {171, 1.0f / 148}, {400, 0}, {98, 0.5f}};
        for (const auto& [x, share] : list) {   // and out again, as often as it turns
            r.Move(x, false);
            CHECK(r.Turned() && std::abs(r.Share(172) - share) < 0.001f);
        }
        CHECK(std::abs(r.Share(240) - 142.0f / 216) < 0.001f);   // a wider strip
    }
    {   // a swipe that never got 80 DIP in shows nothing of it, and ends as it would without, also after a pause
        for (const bool paused : {false, true}) {
            SwipeReturn r;
            for (const float x : {12.0f, 79.0f, 40.0f}) r.Move(x, paused);
            CHECK(!r.Turned() && r.Share(172) == 0);
            for (const SwipeResult result : {SwipeResult::Commit, SwipeResult::Back, SwipeResult::Cancel, SwipeResult::Lost}) CHECK(r.Up(result) == result);
        }
    }
    {   // let go after a turn: nearer than 80 DIP it opens the strip, also in a flick; from there on it does what it would without
        SwipeReturn r;
        for (const float x : {12.0f, 80.0f, 68.0f}) r.Move(x, false);
        CHECK(r.Turned() && r.Up(SwipeResult::Cancel) == SwipeResult::Back && r.Up(SwipeResult::Commit) == SwipeResult::Back);
        r.Move(10, false);
        CHECK(r.Up(SwipeResult::Back) == SwipeResult::Back);
        CHECK(r.Up(SwipeResult::Lost) == SwipeResult::Lost);   // nobody let go
        r.Move(79.9f, false);
        CHECK(r.Up(SwipeResult::Cancel) == SwipeResult::Back);
        r.Move(80, false);
        CHECK(r.Up(SwipeResult::Commit) == SwipeResult::Commit);
    }
    {   // once it has paused the place decides: from 80 DIP on the outline shows and nothing of the strip, nearer the strip alone
        SwipeReturn r;
        for (const float x : {12.0f, 300.0f, 98.0f}) r.Move(x, false);
        CHECK(r.Share(172) == 0.5f);
        r.Move(98, true);   // it rests there
        CHECK(r.Share(172) == 0 && r.Up(SwipeResult::Commit) == SwipeResult::Commit);
        r.Move(80, true);
        CHECK(r.Share(172) == 0 && r.Up(SwipeResult::Cancel) == SwipeResult::Cancel);
        r.Move(79, true);
        CHECK(std::abs(r.Share(172) - 93.0f / 148) < 0.001f && r.Up(SwipeResult::Cancel) == SwipeResult::Back);
        r.Move(120, true);
        CHECK(r.Share(172) == 0);
    }
    {   // so a few DIP over that line are enough then
        SwipeReturn r;
        for (const float x : {12.0f, 84.0f, 78.0f}) r.Move(x, false);
        CHECK(!r.Turned() && r.Share(172) == 0 && r.Up(SwipeResult::Cancel) == SwipeResult::Cancel);
        r.Move(78, true);
        CHECK(r.Share(172) > 0 && r.Up(SwipeResult::Cancel) == SwipeResult::Back);
    }
    {   // the UI thread stalled: the finger may have moved on, and what it did is still waiting
        SwipePause p; p.Move(200, 400, 1000);
        CHECK(!p.Look(1600, true));
        p.Move(700, 400, 1600);
        CHECK(!p.Look(1601, false));
    }
}
