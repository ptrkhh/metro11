#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include <functional>
#include <string>
#include <vector>

struct MenuItem {
    std::wstring name;
    std::function<void()> invoke;
    bool checked = false;   // a tick before the name; every name in a menu with a tick lines up
    bool line = false;      // a thin line above it, unless it is the first
    // With `dismiss` it is a notification, `name` its header. They come first. None of their words get into the log.
    std::wstring text, time;
    std::function<void()> dismiss = nullptr;   // its X: it goes, and the menu stays open
    bool ofNotes = false;   // an item that goes with the last notification
};

// A white popup menu (Windows 8.1's) on `monitor`, drawn at Windows' scale times `size` (the Charms, Start or Switcher size).
// It is as wide as its longest name needs, and sits against `anchor` (DIPs at that size from the monitor's top-left):
// below it when `below`, else above, or on the other side when there is no room, and always fully on screen. It takes the
// keyboard: Up, Down, Enter, Esc; opened by `keyboard`, it starts with its first item highlighted. A tap on another
// window of ours closes the menu without `outside`, and still reaches that window: Start ignores one that closed a menu of
// its own (MenuClosedBy). A tap anywhere else closes it and runs `outside`. UI thread only.
// Notifications make it wider, and it lies beside `anchor` if there is no room below or above. They scroll above their items, or
// where the screen is too low for that, all of it does (menu_rows.h). Delete is the X of the highlighted one.
void OpenMenu(HMONITOR monitor, float size, D2D1_RECT_F anchor, bool below, std::vector<MenuItem> items, HWND owner,
              std::function<void()> outside, bool keyboard = false);
// Gives the foreground back to `owner` first, if the menu has it. Choosing an item closes the menu this way, at once,
// before the item runs; so does Esc.
void CloseMenu(bool animate);
bool MenuOpen();   // not once it is fading
// For `owner`, as it handles a press on itself, at `at` (screen pixels), and has closed the menu, if it was still open:
// whether the press does no more than that. It doesn't if the menu was open when it was made: usually Windows made `owner`
// active before the press arrived, and so closed the menu. That is true only once for each menu, so a second tap counts,
// however soon. Nor does the second tap of a double tap on an item: the first one chose it, so the menu is gone. For that
// one `secondTap` is set: it opens nothing, but may still scroll.
bool MenuClosedBy(HWND owner, POINT at, bool* secondTap = nullptr);
