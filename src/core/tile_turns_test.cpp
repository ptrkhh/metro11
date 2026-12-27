#include "tile_turns.h"
#include "check.h"

int main() {
    Turns t;
    CHECK(t.Faces(0) == 1 && t.Faces(20) == 21 && (Turns{.each = 3}.Faces(20) == 8));
    t.Next(2); CHECK(t.face == 1);
    t.Next(2); t.Next(2); CHECK(t.face == 0);
    t.Next(0); CHECK(t.face == 0);
    t.face = 5; t.Arrived(1); CHECK(t.face == 1);
    t.face = 5; t.Changed(3); CHECK(t.face == 0);
    t.face = 2; t.Changed(3); CHECK(t.face == 2);
    t.Arrived(0); CHECK(t.face == 2);   // nothing new: it stays
}
