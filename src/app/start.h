#pragma once
#include <windows.h>

// The Start screen (spec 9.5): full screen on one monitor, over the taskbar, at Windows' scale times the tray's Start
// size. UI thread only.
inline constexpr UINT kStartImagesMessage = WM_APP + 6;   // the wallpaper arrived
void StartToggle(HMONITOR monitor);   // open on `monitor`, or back to the last app if open
void OpenStart(HMONITOR monitor);
// animate false: at once, with a starting app's splash (mode exit, size change, Explorer's restart, Lock and Power)
void CloseStart(bool animate);
bool StartOpen();
// The bottom-left corner's tip (corners.cpp decides when): a square as tall as the taskbar. Returns its side in pixels.
LONG ShowStartTip(HMONITOR monitor);
void HideStartTip();
void OnStartImages();                 // kStartImagesMessage: the wallpaper arrived
void RedrawStart();                   // in place, if open: what it shows has changed
void RelayoutStart();                 // if open: its monitor rotated, changed or went away (spec 11)
void StartForeground(HWND window);    // another window took the foreground (the mode's hook in edges.cpp)
void ReloadStartWallpaper();          // the toggle came on, or Windows' wallpaper changed
void OnAppsChanged();                 // kAppsMessage: the app list or its icons arrived
void WarmStart(HWND app);             // mode start: load the layout, ask for the app list
