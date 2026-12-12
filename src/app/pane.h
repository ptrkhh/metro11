#pragma once
#include <windows.h>

enum class Page { Settings, About };

// The Settings charm's pane (spec 9.4) and its About page, at the right edge of `monitor`. UI thread only.
void OpenPane(HMONITOR monitor, Page page);
void ClosePane(bool animate);
bool PaneOpen();

// The Power menu (Sleep, Shut down, Restart), above the pane's Power button.
void OpenPowerMenu();

// Before one of Windows' own panels opens from the pane (Wi-Fi list, Quick Settings, the input switcher): the pane stays
// on screen underneath it, and closes once the user moves on to anything else [U].
void KeepPaneForWindowsPanel();
