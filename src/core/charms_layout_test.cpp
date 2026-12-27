#include "check.h"
#include "charms_layout.h"

int main() {
    CHECK(CharmCenterY(2, 800, 100) == 400);   // Start in the middle
    CHECK(CharmCenterY(0, 800, 100) == 200 && CharmCenterY(4, 800, 100) == 600);
    CHECK(CharmAt(400, 800, 100) == 2 && CharmAt(160, 800, 100) == 0 && CharmAt(649, 800, 100) == 4);
    CHECK(CharmAt(140, 800, 100) == -1 && CharmAt(660, 800, 100) == -1);
}
