#include "check.h"
#include "hot_corner.h"

int main() {
    const float h = 800;
    {   // top-right: hint; sliding down along the edge: open; leaving the bar's column: hide
        HotCorner c;
        CHECK(c.Update(300, 400, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 2, h, true) == CornerEvent::Hint);
        CHECK(c.Active());
        CHECK(c.Update(3, 20, h, true) == CornerEvent::None);    // 18 down: not yet
        CHECK(c.Update(2, 30, h, true) == CornerEvent::Open);    // 28 down, still at the edge
        CHECK(c.Update(60, 300, h, true) == CornerEvent::None);  // over the bar
        CHECK(c.Update(90, 300, h, true) == CornerEvent::Hide);  // left it
        CHECK(!c.Active());
    }
    {   // bottom-right, sliding up
        HotCorner c;
        CHECK(c.Update(0, 797, h, true) == CornerEvent::Hint);
        CHECK(c.Update(0, 770, h, true) == CornerEvent::Open);
    }
    {   // the hint alone goes when the cursor heads back into the app   [Review Focus 5]
        HotCorner c;
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        CHECK(c.Update(120, 5, h, true) == CornerEvent::Hide);
    }
    {   // sliding along but away from the edge doesn't open; back at the edge it does
        HotCorner c;
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        CHECK(c.Update(20, 40, h, true) == CornerEvent::None);
        CHECK(c.Update(1, 45, h, true) == CornerEvent::Open);
    }
    {   // not a corner: mid-edge, one step in, or a corner shared with another monitor   [Review Focus 5]
        HotCorner c;
        CHECK(c.Update(0, 400, h, true) == CornerEvent::None);
        CHECK(c.Update(2, 0, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 0, h, false) == CornerEvent::None);
        CHECK(c.Update(0.8f, 0, h, true) == CornerEvent::None);   // the next column in, at 125% (1 px = 0.8 DIP)
    }
    {   // after a reset, the corner counts again only once the cursor has left it
        HotCorner c;
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        c.Reset();
        CHECK(!c.Active());
        CHECK(c.Update(0, 0, h, true) == CornerEvent::None);
        CHECK(c.Update(30, 200, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 1, h, true) == CornerEvent::Hint);
    }
}
