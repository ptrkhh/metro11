#include "check.h"
#include "edge_geometry.h"

static bool Same(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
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

    // the user's widths at 125% (120 dpi): right 4 DIP = 5 px, left 8 DIP = 10 px
    CHECK(Same(StripRect(Edge::Right, RECT{0, 0, 1920, 1200}, 120, kRightStripDip), RECT{1915, 0, 1920, 1200}));
    CHECK(Same(StripRect(Edge::Left, RECT{0, 0, 1920, 1200}, 120, kLeftStripDip), RECT{0, 0, 10, 1200}));
    // half a pixel rounds up: 6 DIP at 125% is 7.5 px
    CHECK(Same(StripRect(Edge::Right, RECT{0, 0, 1920, 1200}, 120, 6.0f), RECT{1912, 0, 1920, 1200}));

    // the left edge of a monitor that doesn't begin at 0: beside another one, and left of the primary one
    const RECT beside{1920, -200, 4480, 1240}, before{-1280, 100, 0, 900};
    CHECK(Same(StripRect(Edge::Left, beside, 144, kLeftStripDip), RECT{1920, -200, 1932, 1240}));
    CHECK(InwardDip(Edge::Left, beside, 144, POINT{1950, 500}) == 20.0f);
    CHECK(Same(StripRect(Edge::Left, before, 96, kLeftStripDip), RECT{-1280, 100, -1272, 900}));
    CHECK(InwardDip(Edge::Left, before, 96, POINT{-1280, 500}) == 0.0f);
    CHECK(InwardDip(Edge::Left, before, 96, POINT{-1200, 500}) == 80.0f);

    // a parked cursor keeps the strip click-through; moving away brings it back   [Review Focus 3]
    const RECT right{1914, 0, 1920, 1280};
    CHECK(!StripShouldReturn(right, 144, 16.0f, POINT{1900, 10}));
    CHECK(StripShouldReturn(right, 144, 16.0f, POINT{1880, 10}));
}
