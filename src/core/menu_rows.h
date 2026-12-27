#pragma once
#include <cstdint>
#include <string>

// The rows of a menu, in DIPs from the top of its first one: `notes` notifications, each `note` high, then `items` items, each
// `item`. The first `scrolling` of them are in a part that is `window` high and scrolls; the others are always there, below it.
struct MenuRows {
    float note = 0, item = 0;
    int notes = 0, items = 0;
    int scrolling = 0;
    float window = 0;

    int Count() const { return notes + items; }
    float Top(int row) const;   // with all of them one below the other. Of Count(): where the last one ends
    float Height() const { return window + Top(Count()) - Top(scrolling); }   // on the screen
    float End() const { return Top(scrolling) - window; }   // the furthest it scrolls; 0: not at all
    int At(float y, float scrolled) const;              // -1: none
    float Showing(int row, float scrolled) const;       // the scroll nearest to `scrolled` that shows all of the row
};
// Within `most`: all there is, or else the notifications scroll above their items; with room for less than three, all scrolls together.
MenuRows PlaceRows(float note, float item, int notes, int items, float most);

std::wstring TimeAgo(int64_t then, int64_t now);   // Unix times: "now" (also for a time to come), "7 min", "3 h", "2 d"
