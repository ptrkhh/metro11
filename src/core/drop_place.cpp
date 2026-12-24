#include "drop_place.h"

DropPlace PlaceAt(float x, float width, float strip, bool sides) {
    if (x < strip) return DropPlace::Cancel;
    if (!sides) return DropPlace::Full;
    const float quarter = (width - strip) / 4;   // of what is free: the outer quarters are the halves
    if (x < strip + quarter) return DropPlace::Left;
    if (x > width - quarter) return DropPlace::Right;
    return DropPlace::Full;
}
