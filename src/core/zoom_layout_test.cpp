#include <cmath>
#include "zoom_layout.h"
#include "check.h"

namespace {
bool Near(float a, float b) { return std::abs(a - b) < 0.01f; }
}

int main() {
    ZoomView v = ZoomOut(6480, 630, 1536, 960);   // (1536 - 240) / 6480
    CHECK(Near(v.scale, 0.2f) && Near(v.left, 120) && Near(v.top, (960 - 630 * 0.2f) / 2));
    v = ZoomOut(700, 630, 1536, 960);             // few tiles: never bigger than 0.4
    CHECK(Near(v.scale, 0.4f) && Near(v.left, 120));
    v = ZoomOut(100000, 630, 1536, 960);          // very many: never smaller than 0.1
    CHECK(Near(v.scale, 0.1f));
    CHECK(Near(ZoomOut(0, 630, 1536, 960).scale, 0.4f));   // no tiles
    CHECK(PinchOut(1) == 0 && PinchOut(1.5f) == 0 && Near(PinchOut(0.8f), 0.5f) && Near(PinchOut(0.6f), 1) && PinchOut(0.1f) == 1);
    CHECK(PinchIn(1) == 0 && PinchIn(0.5f) == 0 && Near(PinchIn(1.3f), 0.5f) && Near(PinchIn(1.6f), 1) && PinchIn(9) == 1);
}
