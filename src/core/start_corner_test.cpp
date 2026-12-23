#include "start_corner.h"
#include "check.h"

int main() {
    StartCorner c;
    CHECK(c.Update(false, false) == TipEvent::None);
    CHECK(c.Update(true, true) == TipEvent::Show);     // the corner's pixel: the tip shows
    CHECK(c.Showing());
    CHECK(c.Update(false, true) == TipEvent::None);    // still on the tip
    CHECK(c.Update(false, false) == TipEvent::Hide);   // off it
    CHECK(c.Update(true, true) == TipEvent::Show);     // back in the corner
    c.Reset();                                         // clicked: hidden, and the cursor is still in the corner
    CHECK(!c.Showing());
    CHECK(c.Update(true, true) == TipEvent::None);     // a cursor resting there doesn't bring it back
    CHECK(c.Update(false, false) == TipEvent::None);   // it left
    CHECK(c.Update(true, true) == TipEvent::Show);     // and came back
}
