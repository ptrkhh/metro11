#pragma once
#include <windows.h>

enum class Page { Settings, About };

// The Settings charm's pane (spec 9.4) and its About page, at the right edge of `monitor`. UI thread only.
void OpenPane(HMONITOR monitor, Page page);
void ClosePane(bool animate);
bool PaneOpen();

// The Power menu (Sleep, Shut down, Restart), above the pane's Power button.
void OpenPowerMenu();
