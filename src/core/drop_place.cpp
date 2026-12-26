#include "drop_place.h"

DropPlace PlaceAt(float x, float y, float width, float height, float strip, bool sides) {
    if (x < strip) return DropPlace::Cancel;
    if (!sides) return DropPlace::Full;
    if (height > width) {   // wherever across: the strip takes nothing from the height
        if (y < height / 4) return DropPlace::Top;
        if (y > height * 3 / 4) return DropPlace::Bottom;
        return DropPlace::Full;
    }
    const float quarter = (width - strip) / 4;   // of what is free: the outer quarters are the halves
    if (x < strip + quarter) return DropPlace::Left;
    if (x > width - quarter) return DropPlace::Right;
    return DropPlace::Full;
}
