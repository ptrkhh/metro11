#include "check.h"
#include "edge_swipe.h"
#include <cmath>
#include <limits>
#include <vector>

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
    {   // swipes recorded on the device in December 2026 (metro11.log): DIPs from the edge and ms, the last one as it was let go
        struct Sample { float dip; uint64_t ms; };
        using Track = std::vector<Sample>;
        constexpr SwipeParams left{.commitDip = kCardCommitDip}, right{.commitDip = 43}, top{.flickDipPerMs = std::numeric_limits<float>::infinity()};   // as in edges.cpp
        const Track slow{{0, 0}, {0, 15}, {0, 24}, {0, 32}, {0, 39}, {0, 48}, {5, 56}, {8, 63}, {12, 72}, {17, 80},
                    {22, 88}, {27, 96}, {32, 104}, {37, 112}, {41, 120}, {44, 128}, {47, 136}, {50, 144}, {53, 152},
                    {56, 160}, {58, 168}, {60, 176}, {62, 184}, {64, 192}, {65, 200}, {66, 208}, {67, 216}, {69, 224},
                    {70, 232}, {70, 240}, {71, 248}, {73, 256}, {74, 264}, {77, 272}, {80, 280}, {84, 288}, {89, 296},
                    {94, 304}, {101, 312}, {107, 320}, {114, 328}, {122, 336}, {132, 344}, {143, 352}, {157, 360},
                    {171, 368}, {186, 377}, {186, 385}};
        const struct { SwipeParams params; Track at; SwipeResult result; } list[] = {
            // quick
            {left, {{0, 0}, {20, 15}, {42, 24}, {72, 31}, {105, 39}, {135, 48}, {162, 55}, {188, 64}, {188, 72}}, SwipeResult::Commit},
            {left, slow, SwipeResult::Commit},
            // the same, let go half way: of that the log has none
            {left, Track(slow.begin(), slow.begin() + 31), SwipeResult::Cancel},
            // in, and back out
            {left, {{0, 0}, {0, 15}, {0, 23}, {10, 31}, {20, 39}, {33, 47}, {45, 55}, {57, 63}, {68, 71}, {78, 79},
                    {89, 87}, {98, 95}, {107, 103}, {115, 111}, {122, 119}, {126, 127}, {131, 135}, {134, 143},
                    {137, 151}, {138, 159}, {139, 167}, {139, 175}, {139, 183}, {139, 191}, {139, 199}, {139, 207},
                    {121, 215}, {106, 223}, {90, 231}, {78, 239}, {65, 247}, {52, 255}, {40, 263}, {28, 272},
                    {18, 279}, {12, 288}, {8, 296}, {6, 303}, {3, 311}, {2, 319}, {0, 327}, {0, 336}}, SwipeResult::Back},
            // a tap at the right edge
            {right, {{3, 0}, {8, 16}, {8, 24}}, SwipeResult::Tap},
            // from the top, where only how far in it is let go counts
            {top, {{0, 0}, {0, 0}, {0, 15}, {14, 15}, {23, 31}, {35, 31}, {46, 47}, {59, 47}, {70, 62}, {82, 62},
                    {95, 78}, {107, 78}, {120, 93}, {133, 93}, {144, 109}, {157, 109}, {166, 125}, {178, 125},
                    {186, 140}, {195, 140}, {202, 156}, {208, 156}, {214, 172}, {218, 172}}, SwipeResult::Commit},
        };
        for (const auto& [params, at, result] : list) {
            EdgeSwipe s(params);
            s.Down(at.front().dip, at.front().ms);
            for (size_t i = 1; i + 1 < at.size(); ++i) s.Move(at[i].dip, at[i].ms);
            CHECK(s.Up(at.back().dip, at.back().ms) == result);
        }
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
