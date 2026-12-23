#include "zoom_layout.h"
#include <algorithm>

namespace {
constexpr float kMargin = 120;
}

ZoomView ZoomOut(float gridWidth, float gridHeight, float screenWidth, float screenHeight) {
    // No tiles: the largest scale. Otherwise the widest fit, kept within 0.1-0.4.
    const float fit = gridWidth > 0 ? (screenWidth - 2 * kMargin) / gridWidth : 0.4f;
    ZoomView v;
    v.scale = std::clamp(fit, 0.1f, 0.4f);
    v.left = kMargin;
    v.top = (screenHeight - gridHeight * v.scale) / 2;
    return v;
}

// ponytail: linear in the ratio; the view eases it, no curve here
float PinchOut(float ratio) { return std::clamp((1 - ratio) / 0.4f, 0.0f, 1.0f); }
float PinchIn(float ratio) { return std::clamp((ratio - 1) / 0.6f, 0.0f, 1.0f); }
