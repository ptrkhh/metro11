#pragma once
#include "swipe.h"

// Monitor-relative DIPs.
struct CardPose {
    float x, y, w, h;
    bool operator==(const CardPose&) const = default;
};
inline constexpr float kBarWidthDip = 86.0f;   // placeholder; Plan 3 measures the real charms bar
// Right: bar kBarWidthDip wide, full height, x = max(monW - kBarWidthDip, fingerX).
// Left: card monW * 2 / 5 by monH * 2 / 5, vertically centred, right edge at fingerX.
// Top: the same card size, centred on the finger.
CardPose PoseFor(Edge e, float fingerXDip, float fingerYDip, float monWDip, float monHDip);
