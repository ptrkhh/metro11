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
    {   // straight from the corner to what the hint shows, never along the edge: open, too
        HotCorner c;
        CHECK(c.Update(60, 300, h, true, true) == CornerEvent::None);   // no hint yet: its place alone opens nothing
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        CHECK(c.Update(40, 150, h, true) == CornerEvent::None);
        CHECK(c.Update(60, 300, h, true, true) == CornerEvent::Open);
        CHECK(c.Update(60, 350, h, true, true) == CornerEvent::None);   // once
        CHECK(c.Update(90, 350, h, true) == CornerEvent::Hide);
    }
    {   // a button goes down beside what the hint shows: a drag in the app. The hint goes, and letting go shows nothing
        HotCorner c;
        CHECK(c.Update(0, 799, h, true) == CornerEvent::Hint);
        CHECK(c.Update(0, 799, h, true, false, true) == CornerEvent::Hide && !c.Active());
        CHECK(c.Update(0, 799, h, true) == CornerEvent::None);          // let go there: the cursor has to leave the corner first
        CHECK(c.Update(60, 300, h, true, true) == CornerEvent::None);
        CHECK(c.Update(0, 799, h, true) == CornerEvent::Hint);
    }
    {   // on what the hint shows it is a click there: the hint stays, and opens nothing by itself meanwhile
        HotCorner c;
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        CHECK(c.Update(2, 300, h, true, true, true) == CornerEvent::None && c.Active());
        CHECK(c.Update(60, 300, h, true, true) == CornerEvent::Open);
        CHECK(c.Update(60, 300, h, true, false, true) == CornerEvent::None && c.Active());   // the open bar stays under a press
    }
    {   // not a corner: mid-edge, one step in, or a corner shared with another monitor   [Review Focus 5]
        HotCorner c;
        CHECK(c.Update(0, 400, h, true) == CornerEvent::None);
        CHECK(c.Update(2, 0, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 0, h, false) == CornerEvent::None);
        CHECK(c.Update(0.8f, 0, h, true) == CornerEvent::None);   // the next column in, at 125% (1 px = 0.8 DIP)
    }
    {   // only the top corner, as at the left edge: the bottom one never answers, also from the open state on
        HotCorner c{CornerParams{.bottom = false}};
        CHECK(c.Update(0, 799, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 760, h, true) == CornerEvent::None);
        CHECK(!c.Active());
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        CHECK(c.Update(0, 30, h, true) == CornerEvent::Open);
        CHECK(c.Update(200, 799, h, true) == CornerEvent::Hide);
        CHECK(c.Update(0, 799, h, true) == CornerEvent::None);
    }
    {   // only the bottom corner
        HotCorner c{CornerParams{.top = false}};
        CHECK(c.Update(0, 0, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 40, h, true) == CornerEvent::None);
        CHECK(!c.Active());
        CHECK(c.Update(0, 799, h, true) == CornerEvent::Hint);
        CHECK(c.Update(0, 770, h, true) == CornerEvent::Open);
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
