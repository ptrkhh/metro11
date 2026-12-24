#include "check.h"
#include "drop_place.h"

int main() {
    // the strip takes 216 of 1536, so a quarter of what is free is 330
    CHECK(PlaceAt(100, 1536, 216, true) == DropPlace::Cancel);
    CHECK(PlaceAt(217, 1536, 216, true) == DropPlace::Left);
    CHECK(PlaceAt(545, 1536, 216, true) == DropPlace::Left);
    CHECK(PlaceAt(547, 1536, 216, true) == DropPlace::Full);
    CHECK(PlaceAt(1205, 1536, 216, true) == DropPlace::Full);
    CHECK(PlaceAt(1207, 1536, 216, true) == DropPlace::Right);
    CHECK(PlaceAt(0, 1536, 0, true) == DropPlace::Left);        // from the top edge there is no strip
    CHECK(PlaceAt(1500, 1536, 216, false) == DropPlace::Full);  // it can't be snapped
    CHECK(PlaceAt(100, 1536, 216, false) == DropPlace::Cancel);
}
