#pragma once
#include <windows.h>
#include "ui.h"

// What lies under everything else on Start: Windows' wallpaper under a wash, or a plain colour. UI thread only.
inline constexpr UINT kStartImagesMessage = WM_APP + 6;   // the wallpaper arrived
void WarmStartBackground(HWND app);   // mode start: `app` gets kStartImagesMessage; loads the wallpaper if wanted
void ReloadStartWallpaper();          // the toggle came on, or Windows' wallpaper changed
void OnStartImages();                 // kStartImagesMessage: the wallpaper arrived
// For a build: makes the background for StartMon(), and asks for the wallpaper at its size if it is wanted.
ui::wuc::SpriteVisual BuildBackground();
const ui::wuc::SpriteVisual& StartBackground();   // the one last made
