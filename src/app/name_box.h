#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include <functional>
#include <string>

// A small white box over Start that asks for a group's name, with Windows' own text field in it, so the touch keyboard and
// other languages work. UI thread only. `current` is in it, selected. It is on `monitor`, drawn at Windows' scale times
// `size`; its text begins where `anchor` does (DIPs at that size from the monitor's top-left), at the anchor's middle
// height, and it is always fully on screen. Opened by touch, it asks for the touch keyboard.
// Enter, or another window of ours taking the foreground, closes it and then runs `done` with the text. Esc only closes
// it. Another program taking the foreground does nothing here: that closes `owner` (StartForeground), and so the box.
// Closing gives the foreground back to `owner`, a layer of ours, if the box has it.
void AskName(HMONITOR monitor, float size, D2D1_RECT_F anchor, const std::wstring& current, HWND owner,
             std::function<void(const std::wstring&)> done);
bool NameBoxOpen();
bool SaveNameBox();    // as Enter. False: it isn't open
void CloseNameBox();   // as Esc. Nothing if it isn't open
