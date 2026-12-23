#pragma once

struct ZoomView {
    float scale = 1, left = 0, top = 0;   // a point (x, y) of the tile area shows at (left + x * scale, top + y * scale)
};
ZoomView ZoomOut(float gridWidth, float gridHeight, float screenWidth, float screenHeight);   // 120 DIP margins; 0.1-0.4
// How far a pinch has come from one view to the other, 0-1, for the fingers' distance over its distance at the start.
float PinchOut(float ratio);   // 0 at 1, 1 at 0.6 and below
float PinchIn(float ratio);    // 0 at 1, 1 at 1.6 and above
