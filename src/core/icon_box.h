#pragma once
#include <d2d1.h>

// Where the programs' icons lie beside the clock box, or above it where there is no room. DIPs from the monitor's top-left.
inline constexpr float kIconCell = 40, kIconBoxPad = 8, kIconBoxGap = 6;
inline constexpr int kIconRows = 3;

struct IconBox {
    float x = 0, y = 0, w = 0, h = 0;   // w 0: there is nothing to show
    bool beside = true;                 // else above the clock
    int columns = 0;
    D2D1_RECT_F Cell(int i) const;      // beside: down, then to the right; above: to the right, then down
    int At(float px, float py, int count) const;   // the icon there, or -1
};

IconBox PlaceIcons(int count, D2D1_RECT_F clock, float right);   // right: where the bar begins
