#pragma once
#include <windows.h>

// The bottom-left corner's tip (corners.cpp decides when): a square as tall as the taskbar. UI thread only.
LONG StartTipSide(HMONITOR monitor);   // in pixels. The switcher's Start button is as large, in the same place
LONG ShowStartTip(HMONITOR monitor);   // returns its side
void HideStartTip();
