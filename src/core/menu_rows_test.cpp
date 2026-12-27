#include "check.h"
#include "menu_rows.h"

int main() {
    // As a tile's menu: 56 DIP for a notification, 40 for an item. 11 items take 440.
    const auto rows = [](int notes, int items, float most) { return PlaceRows(56, 40, notes, items, most); };

    MenuRows r = rows(0, 4, 700);   // any other menu
    CHECK(r.scrolling == 0 && r.window == 0 && r.End() == 0 && r.Height() == 160);
    CHECK(r.At(-1, 0) == -1 && r.At(0, 0) == 0 && r.At(39.9f, 0) == 0 && r.At(40, 0) == 1 && r.At(159, 0) == 3 && r.At(160, 0) == -1);

    r = rows(2, 11, 928);   // all of it fits: nothing scrolls
    CHECK(r.scrolling == 2 && r.window == 112 && r.End() == 0 && r.Height() == 552);
    CHECK(r.At(111, 0) == 1 && r.At(112, 0) == 2 && r.At(151, 0) == 2 && r.At(551, 0) == 12 && r.At(552, 0) == -1);

    r = rows(20, 11, 928);   // the list has what the items leave it
    CHECK(r.scrolling == 20 && r.window == 488 && r.End() == 1120 - 488 && r.Height() == 928);
    CHECK(r.At(0, 0) == 0 && r.At(487, 0) == 8 && r.At(0, 100) == 1 && r.At(487, r.End()) == 19);
    CHECK(r.At(488, 0) == 20 && r.At(488, r.End()) == 20 && r.At(927, 300) == 30);   // the items stay
    CHECK(r.Showing(0, 100) == 0 && r.Showing(5, 100) == 100 && r.Showing(19, 0) == r.End() && r.Showing(8, 0) == 9 * 56 - 488);
    CHECK(r.Showing(25, 100) == 100);

    r = rows(20, 11, 440 + 3 * 56);   // exactly three rows are enough
    CHECK(r.scrolling == 20 && r.window == 168);
    r = rows(20, 11, 440 + 3 * 56 - 1);   // less: all scrolls together
    CHECK(r.scrolling == 31 && r.window == 607 && r.End() == 1560 - 607 && r.Height() == 607);
    CHECK(r.At(606, 0) == 10 && r.At(606, r.End()) == 30 && r.At(0, 1120) == 20 && r.At(607, 0) == -1);
    CHECK(r.Showing(30, 0) == r.End() && r.Showing(20, 1200) == 1120);
    r = rows(2, 11, 440 + 2 * 56);   // two that fit don't scroll, though three wouldn't
    CHECK(r.scrolling == 2 && r.End() == 0);
    CHECK(rows(1, 11, 482).scrolling == 12 && rows(0, 11, 400).scrolling == 11);   // nor is an item ever out of reach

    CHECK(TimeAgo(1000, 1000) == L"now" && TimeAgo(1000, 1059) == L"now" && TimeAgo(5000, 1000) == L"now");
    CHECK(TimeAgo(1000, 1060) == L"1 min" && TimeAgo(0, 7 * 60 + 59) == L"7 min" && TimeAgo(0, 3599) == L"59 min");
    CHECK(TimeAgo(0, 3600) == L"1 h" && TimeAgo(0, 86399) == L"23 h" && TimeAgo(0, 86400) == L"1 d" && TimeAgo(0, 3 * 86400 - 1) == L"2 d");
}
