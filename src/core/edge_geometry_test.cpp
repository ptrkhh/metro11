#include "check.h"
#include "edge_geometry.h"

static bool Same(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

static bool At(float x, float y, DWORD orientation, const RECT& monitor, LONG wantX, LONG wantY) {
    const POINT p = OnMonitor(x, y, orientation, monitor);
    return p.x == wantX && p.y == wantY;
}

int main() {
    const RECT land{0, 0, 1920, 1280};   // 150% scale = 144 dpi
    CHECK(Same(StripRect(Edge::Left, land, 144, 4.0f), RECT{0, 0, 6, 1280}));
    CHECK(Same(StripRect(Edge::Right, land, 144, 4.0f), RECT{1914, 0, 1920, 1280}));
    // rotated to portrait   [Review Focus 4]
    CHECK(Same(StripRect(Edge::Right, RECT{0, 0, 1280, 1920}, 144, 4.0f), RECT{1274, 0, 1280, 1920}));
    // never thinner than 1 px
    CHECK(Same(StripRect(Edge::Left, RECT{0, 0, 800, 600}, 96, 0.2f), RECT{0, 0, 1, 600}));

    CHECK(InwardDip(Edge::Right, land, 144, POINT{1890, 500}) == 20.0f);

    // the default width at 125% (120 dpi): 4 DIP = 5 px
    CHECK(Same(StripRect(Edge::Right, RECT{0, 0, 1920, 1200}, 120, kSideStripDip), RECT{1915, 0, 1920, 1200}));
    CHECK(Same(StripRect(Edge::Left, RECT{0, 0, 1920, 1200}, 120, kSideStripDip), RECT{0, 0, 5, 1200}));
    // half a pixel rounds up: 6 DIP at 125% is 7.5 px
    CHECK(Same(StripRect(Edge::Right, RECT{0, 0, 1920, 1200}, 120, 6.0f), RECT{1912, 0, 1920, 1200}));

    // the left edge of a monitor that doesn't begin at 0: beside another one, and left of the primary one
    const RECT beside{1920, -200, 4480, 1240}, before{-1280, 100, 0, 900};
    CHECK(Same(StripRect(Edge::Left, beside, 144, 8), RECT{1920, -200, 1932, 1240}));
    CHECK(InwardDip(Edge::Left, beside, 144, POINT{1950, 500}) == 20.0f);
    CHECK(Same(StripRect(Edge::Left, before, 96, 8), RECT{-1280, 100, -1272, 900}));
    CHECK(InwardDip(Edge::Left, before, 96, POINT{-1280, 500}) == 0.0f);
    CHECK(InwardDip(Edge::Left, before, 96, POINT{-1200, 500}) == 80.0f);

    // a parked cursor keeps the strip click-through; moving away brings it back   [Review Focus 3]
    const RECT right{1914, 0, 1920, 1280};
    CHECK(!StripShouldReturn(right, 144, 16.0f, POINT{1900, 10}));
    CHECK(StripShouldReturn(right, 144, 16.0f, POINT{1880, 10}));

    // a corner between two monitors holds the cursor, the edge between the corners doesn't
    const auto stops = [](const RECT& m, POINT to, LONG x, LONG y) { return StopsInCorner(m, 30, to) && to.x == x && to.y == y; };
    const auto passes = [](const RECT& m, POINT to) { const POINT was = to; return !StopsInCorner(m, 30, to) && to.x == was.x && to.y == was.y; };
    const RECT main{0, 0, 1920, 1080};
    CHECK(stops(main, POINT{-5, 0}, 0, 0));
    CHECK(stops(main, POINT{-40, 29}, 0, 29));
    CHECK(passes(main, POINT{-1, 30}));
    CHECK(passes(main, POINT{-1, 1049}));
    CHECK(stops(main, POINT{-1, 1050}, 0, 1050));
    CHECK(stops(main, POINT{1925, 1079}, 1919, 1079));
    CHECK(stops(RECT{-1842, 0, 0, 1036}, POINT{3, 10}, -1, 10));
    // the same with one above or below
    CHECK(stops(main, POINT{10, -3}, 10, 0));
    CHECK(stops(main, POINT{1900, 1085}, 1900, 1079));
    CHECK(passes(main, POINT{960, -3}));

    // sliding on from there: corners of 30 px, a column of 200, a push of 100
    const RECT leftward{-1842, 0, 0, 1036};
    const auto slide = [](EdgeSlide& s, const RECT& m, POINT& at, LONG dx, LONG dy, int times = 1) {   // how often the edge held it
        int held = 0;
        for (; times > 0; --times) {
            POINT to{at.x + dx, at.y + dy};
            held += s.Holds(m, 30, 200, 100, at, to);
            at = to;
        }
        return held;
    };
    {   // down from the top left, askew all the way: it stays on the edge
        EdgeSlide s;
        POINT at{0, 0};
        CHECK(slide(s, main, at, -4, 10, 90) == 90 && at.x == 0 && at.y == 900);
    }
    {   // the right edge, from both corners
        EdgeSlide s;
        POINT at{-1, 5};
        CHECK(slide(s, leftward, at, 9, 10, 90) == 90 && at.x == -1 && at.y == 905);
        at = {-1, 1035};
        CHECK(slide(s, leftward, at, 9, -10, 90) == 90 && at.x == -1 && at.y == 135);
    }
    {   // a push across goes through, a small one doesn't, nor do several with sliding in between
        EdgeSlide s;
        POINT at{0, 0};
        slide(s, main, at, 0, 10, 20);
        CHECK(slide(s, main, at, -20, 2, 5) == 5 && at.x == 0);
        CHECK(slide(s, main, at, 0, 10, 10) == 0);
        CHECK(slide(s, main, at, -20, 2, 5) == 5 && at.x == 0);
        CHECK(slide(s, main, at, -20, 2) == 0 && at.x == -20);
    }
    {   // in among what has opened, and back over the edge: held. Further in it is over, and the edge is open again
        EdgeSlide s;
        POINT at{0, 0};
        slide(s, main, at, 0, 10, 20);
        slide(s, main, at, 15, 5, 10);
        CHECK(slide(s, main, at, -15, 5, 11) == 1 && at.x == 0);
        slide(s, main, at, 25, 5, 10);
        slide(s, main, at, -25, 5, 10);
        CHECK(slide(s, main, at, -5, 10) == 0 && at.x == -5);
    }
    {   // not from beside the corner, from the middle of the edge or from the bottom left
        for (POINT at : {POINT{1, 0}, POINT{0, 30}, POINT{0, 1079}}) {
            EdgeSlide s;
            CHECK(slide(s, main, at, -4, at.y > 500 ? -10 : 40) == 0 && at.x < 0);
        }
    }

    // Windows' panels on another monitor, as they lay on the user's main one: Search, Notification Center, Quick Settings
    const RECT second{-1842, 0, 0, 1036};
    CHECK(Same(OnOtherMonitor(RECT{460, 142, 1460, 1080}, main, second), RECT{-1421, 98, -421, 1036}));
    CHECK(Same(OnOtherMonitor(RECT{1470, 0, 1920, 1080}, main, second), RECT{-450, 0, 0, 1036}));
    CHECK(Same(OnOtherMonitor(RECT{1440, 0, 1920, 1040}, main, second), RECT{-480, 0, 0, 996}));
    // one that is larger than the other monitor
    CHECK(Same(OnOtherMonitor(RECT{460, 142, 1460, 1080}, main, RECT{1920, 0, 2720, 600}), RECT{1920, 0, 2720, 600}));

    // the top edge: 12 DIP at 125% is 15 px, and its last row is still less than 12 DIP in
    CHECK(Same(StripRect(Edge::Top, beside, 120, kTopStripDip), RECT{1920, -200, 4480, -185}));
    CHECK(InwardDip(Edge::Top, beside, 120, POINT{2000, -200}) == 0.0f);
    CHECK(InwardDip(Edge::Top, beside, 120, POINT{2000, -186}) < 12.0f);
    CHECK(InwardDip(Edge::Top, beside, 120, POINT{2000, -50}) == 120.0f);

    // The touchscreen's own corners, named as it is built in, on the screen however the device is turned.
    const RECT wide{1920, -200, 3840, 1000}, tall{-1200, 100, 0, 2020};
    // as it is built in
    CHECK(At(0, 0, DMDO_DEFAULT, wide, 1920, -200));   // top left
    CHECK(At(1, 0, DMDO_DEFAULT, wide, 3839, -200));   // top right
    CHECK(At(0, 1, DMDO_DEFAULT, wide, 1920, 999));    // bottom left
    CHECK(At(1, 1, DMDO_DEFAULT, wide, 3839, 999));    // bottom right
    // turned clockwise: its left edge is at the top, its bottom left corner is the screen's top left one
    CHECK(At(0, 0, DMDO_90, tall, -1, 100));
    CHECK(At(1, 0, DMDO_90, tall, -1, 2019));
    CHECK(At(0, 1, DMDO_90, tall, -1200, 100));
    CHECK(At(1, 1, DMDO_90, tall, -1200, 2019));
    // upside down
    CHECK(At(0, 0, DMDO_180, wide, 3839, 999));
    CHECK(At(1, 0, DMDO_180, wide, 1920, 999));
    CHECK(At(0, 1, DMDO_180, wide, 3839, -200));
    CHECK(At(1, 1, DMDO_180, wide, 1920, -200));
    // turned the other way: its right edge is at the top, its top right corner is the screen's top left one
    CHECK(At(0, 0, DMDO_270, tall, -1200, 2019));
    CHECK(At(1, 0, DMDO_270, tall, -1200, 100));
    CHECK(At(0, 1, DMDO_270, tall, -1, 2019));
    CHECK(At(1, 1, DMDO_270, tall, -1, 100));
    // a place that isn't the same from two sides: a quarter along the top as built in, right below it
    CHECK(At(0.25f, 0, DMDO_90, RECT{0, 0, 1201, 1921}, 1200, 480));
    CHECK(At(0.25f, 0, DMDO_270, RECT{0, 0, 1201, 1921}, 0, 1440));
    // a touchscreen that reports a little more than it says it does
    CHECK(At(1.01f, -0.01f, DMDO_DEFAULT, wide, 3839, -200));
}
