#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include <functional>
#include <string>
#include <vector>

struct MenuItem {
    std::wstring name;
    std::function<void()> invoke;
};

// A white popup menu (Windows 8.1's) on `monitor`, drawn at Windows' scale times `size` (the Charms or Start size).
// It sits against `anchor` (DIPs at that size from the monitor's top-left): below it when `below`, else above, kept on
// screen. It takes the keyboard: Up, Down, Enter, Esc (Esc gives the foreground back to `owner`). A tap on another
// window of ours closes just the menu; a tap anywhere else closes it and runs `outside`. UI thread only.
void OpenMenu(HMONITOR monitor, float size, D2D1_RECT_F anchor, bool below, std::vector<MenuItem> items, HWND owner,
              std::function<void()> outside);
void CloseMenu(bool animate);
