#include "check.h"
#include "charms_layout.h"

int main() {
    CHECK(CharmCenterY(1, 800, 100) == 400);   // Start in the middle
    CHECK(CharmCenterY(0, 800, 100) == 300 && CharmCenterY(2, 800, 100) == 500);
    CHECK(CharmAt(400, 800, 100) == 1);
    CHECK(CharmAt(260, 800, 100) == 0);    // 40 above Search's centre
    CHECK(CharmAt(549, 800, 100) == 2);
    CHECK(CharmAt(240, 800, 100) == -1);   // above the charms
    CHECK(CharmAt(560, 800, 100) == -1);   // below them
}
