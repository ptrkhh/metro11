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
bool WillMaximize(HWND window);   // it is shown normally, and forced maximize is about to change that
std::wstring ExeName(HWND window);   // its program's file name; empty if that can't be read
