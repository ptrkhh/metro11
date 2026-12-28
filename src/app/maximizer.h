#pragma once
#include <windows.h>
#include <string>
#include <vector>

// Forced maximize (spec 9.8) while Windows 8 mode is on. Starting also maximizes the windows already open.
void StartMaximizer(const std::vector<std::wstring>& exclusions);
void StopMaximizer();
// It fills the screen as far as it ever will: maximized, snapped or full screen, or excluded from forced maximize, or
// given up on.
bool FillsScreen(HWND window);
bool IsLeftAlone(HWND window);    // the user excluded its program from forced maximize
bool WillMaximize(HWND window);   // it is shown normally, and forced maximize is about to change that
// Asks Windows to maximize it, also if it is snapped or minimized, if forced maximize would do that were it shown normally.
// False: it stays as it is: a small one of a fixed size, one the user excluded, an administrator's, or it covers the screen.
bool MaximizeAnyway(HWND window);
std::wstring ExeName(HWND window);   // its program's file name; empty if that can't be read
