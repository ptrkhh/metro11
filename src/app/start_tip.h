#pragma once
#include <windows.h>

// The bottom-left corner's tip (corners.cpp decides when): a square as tall as the taskbar. UI thread only.
LONG ShowStartTip(HMONITOR monitor);   // returns its side in pixels
void HideStartTip();
