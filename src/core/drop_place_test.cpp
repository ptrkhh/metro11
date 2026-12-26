#include <initializer_list>
#include "check.h"
#include "drop_place.h"

int main() {
    // the strip takes 216 of 1536, so a quarter of what is free is 330
    CHECK(PlaceAt(100, 480, 1536, 960, 216, true) == DropPlace::Cancel);
    CHECK(PlaceAt(217, 480, 1536, 960, 216, true) == DropPlace::Left);
    CHECK(PlaceAt(545, 480, 1536, 960, 216, true) == DropPlace::Left);
    CHECK(PlaceAt(547, 480, 1536, 960, 216, true) == DropPlace::Full);
    CHECK(PlaceAt(1205, 480, 1536, 960, 216, true) == DropPlace::Full);
    CHECK(PlaceAt(1207, 480, 1536, 960, 216, true) == DropPlace::Right);
    CHECK(PlaceAt(0, 480, 1536, 960, 0, true) == DropPlace::Left);        // from the top edge there is no strip
    CHECK(PlaceAt(1500, 480, 1536, 960, 216, false) == DropPlace::Full);  // it can't be snapped
    CHECK(PlaceAt(100, 480, 1536, 960, 216, false) == DropPlace::Cancel);
    CHECK(PlaceAt(217, 10, 1536, 960, 216, true) == DropPlace::Left);   // here the height doesn't count
    CHECK(PlaceAt(768, 10, 1536, 960, 216, true) == DropPlace::Full);
    CHECK(PlaceAt(10, 480, 960, 960, 0, true) == DropPlace::Left);      // as high as wide: not portrait

    // in portrait the quarters are the height's, 384 of 1536, wherever across
    for (const float x : {217.0f, 588.0f, 959.0f}) {
        CHECK(PlaceAt(x, 0, 960, 1536, 216, true) == DropPlace::Top);
        CHECK(PlaceAt(x, 383, 960, 1536, 216, true) == DropPlace::Top);
        CHECK(PlaceAt(x, 385, 960, 1536, 216, true) == DropPlace::Full);
        CHECK(PlaceAt(x, 1151, 960, 1536, 216, true) == DropPlace::Full);
        CHECK(PlaceAt(x, 1153, 960, 1536, 216, true) == DropPlace::Bottom);
        CHECK(PlaceAt(x, 1536, 960, 1536, 216, true) == DropPlace::Bottom);
        CHECK(PlaceAt(x, 100, 960, 1536, 216, false) == DropPlace::Full);
        CHECK(PlaceAt(x, 1500, 960, 1536, 216, false) == DropPlace::Full);
    }
    for (const float y : {100.0f, 768.0f, 1500.0f}) CHECK(PlaceAt(100, y, 960, 1536, 216, true) == DropPlace::Cancel);
    CHECK(PlaceAt(0, 1500, 960, 1536, 0, true) == DropPlace::Bottom);   // without the strip
}
