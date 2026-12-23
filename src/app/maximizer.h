#pragma once
#include <windows.h>
#include <string>
#include <vector>

// Forced maximize (spec 9.8) while Windows 8 mode is on. Starting also maximizes the windows already open.
void StartMaximizer(const std::vector<std::wstring>& exclusions);
void StopMaximizer();
bool WillMaximize(HWND window);   // forced maximize still has something to do for it, or has given up on it
