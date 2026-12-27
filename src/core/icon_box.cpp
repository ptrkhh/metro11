#include "icon_box.h"

D2D1_RECT_F IconBox::Cell(int i) const {
    const int column = beside ? i / kIconRows : i % columns;
    const int row = beside ? i % kIconRows : i / columns;
    const float left = x + kIconBoxPad + column * kIconCell;
    const float top = y + (beside ? 0 : kIconBoxPad / 2) + row * kIconCell;
    return {left, top, left + kIconCell, top + kIconCell};
}

int IconBox::At(float px, float py, int count) const {
    for (int i = 0; i < count; ++i) {
        const D2D1_RECT_F c = Cell(i);
        if (px >= c.left && px < c.right && py >= c.top && py < c.bottom) return i;
    }
    return -1;
}

IconBox PlaceIcons(int count, D2D1_RECT_F clock, float right) {
    IconBox box;
    if (count <= 0) return box;
    box.columns = (count + kIconRows - 1) / kIconRows;
    box.x = clock.right + kIconBoxGap;
    box.y = clock.top;
    box.w = box.columns * kIconCell + 2 * kIconBoxPad;
    box.h = kIconRows * kIconCell;   // the clock box's height
    if (box.x + box.w <= right) return box;
    box.beside = false;
    box.x = clock.left;
    box.w = clock.right - clock.left;
    box.columns = static_cast<int>((box.w - 2 * kIconBoxPad) / kIconCell);
    box.h = (count + box.columns - 1) / box.columns * kIconCell + kIconBoxPad;
    box.y = clock.top - kIconBoxGap - box.h;
    return box;
}
