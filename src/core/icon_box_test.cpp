// icon_box_test.cpp
#include "check.h"
#include "icon_box.h"

int main() {
    const D2D1_RECT_F clock{48, 784, 438, 904};
    CHECK(PlaceIcons(0, clock, 1450).w == 0);
    const IconBox b = PlaceIcons(9, clock, 1450);
    CHECK(b.beside && b.x == 444 && b.y == 784 && b.w == 136 && b.h == 120 && b.columns == 3);
    CHECK(b.Cell(0).left == 452 && b.Cell(0).top == 784 && b.Cell(2).top == 864 && b.Cell(3).left == 492 && b.Cell(3).top == 784);
    CHECK(b.At(500, 790, 9) == 3 && b.At(446, 790, 9) == -1 && b.At(500, 780, 9) == -1);
    CHECK(PlaceIcons(10, clock, 1450).columns == 4 && PlaceIcons(10, clock, 1450).At(580, 870, 10) == -1);   // an empty cell
    const IconBox a = PlaceIcons(12, clock, 599);                        // portrait, large: no room beside
    CHECK(!a.beside && a.x == 48 && a.w == 390 && a.columns == 9 && a.h == 88 && a.y == 784 - 6 - 88);
    CHECK(a.Cell(0).left == 56 && a.Cell(0).top == a.y + 4 && a.Cell(9).left == 56 && a.Cell(9).top == a.y + 44);
}
