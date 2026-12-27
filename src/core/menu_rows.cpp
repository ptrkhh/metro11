#include "menu_rows.h"
#include <algorithm>

namespace {
constexpr float kFewest = 3;   // notifications that scroll by themselves
}

float MenuRows::Top(int row) const { return float(std::min(row, notes)) * note + float(std::max(row - notes, 0)) * item; }

int MenuRows::At(float y, float scrolled) const {
    if (y < 0) return -1;
    const bool scrolls = y < window;
    y += scrolls ? scrolled : Top(scrolling) - window;
    const float items0 = Top(notes);
    const int row = y < items0 ? int(y / note) : notes + int((y - items0) / item);
    return row < (scrolls ? scrolling : Count()) ? row : -1;
}

float MenuRows::Showing(int row, float scrolled) const {
    if (row >= scrolling) return scrolled;
    return std::clamp(scrolled, Top(row + 1) - window, Top(row));
}

MenuRows PlaceRows(float note, float item, int notes, int items, float most) {
    MenuRows r{note, item, notes, items};
    const float below = float(items) * item;
    if (r.Top(r.Count()) <= most) {
        r.scrolling = notes;
        r.window = r.Top(notes);
    } else if (notes && most - below >= kFewest * note) {
        r.scrolling = notes;
        r.window = most - below;
    } else {
        r.scrolling = r.Count();
        r.window = most;
    }
    return r;
}

std::wstring TimeAgo(int64_t then, int64_t now) {
    const int64_t minutes = (now - then) / 60;
    if (minutes < 1) return L"now";
    if (minutes < 60) return std::to_wstring(minutes) + L" min";
    if (minutes < 24 * 60) return std::to_wstring(minutes / 60) + L" h";
    return std::to_wstring(minutes / (24 * 60)) + L" d";
}
