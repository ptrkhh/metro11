#include "charms_layout.h"
#include <cmath>

float CharmCenterY(int index, float barHeight, float pitch) { return barHeight / 2 + float(index - 1) * pitch; }

int CharmAt(float y, float barHeight, float pitch) {
    const int i = int(std::lround((y - barHeight / 2) / pitch)) + 1;
    return i >= 0 && i < kCharmCount && std::abs(y - CharmCenterY(i, barHeight, pitch)) <= pitch / 2 ? i : -1;
}
