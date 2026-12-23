#pragma once
#include <windows.h>

// The Start screen (spec 9.5): full screen on one monitor, over the taskbar, at Windows' scale times the tray's Start
// size. UI thread only.
void StartToggle(HMONITOR monitor);   // open on `monitor`, or back to the last app if open
void OpenStart(HMONITOR monitor);
void CloseStart(bool animate);        // animate false: at once (mode exit, size change)
void RedrawStart();                   // in place, if open: what it shows has changed
void RelayoutStart();                 // if open: its monitor rotated, changed or went away (spec 11)
void StartForeground(HWND window);    // another window took the foreground (the mode's hook in edges.cpp)
void OnAppsChanged();                 // kAppsMessage: the app list or its icons arrived
void WarmStart(HWND app);             // mode start: load the layout, ask for the app list
