#pragma once
#include <windows.h>

enum class Page { Settings, About, Personalize, Options };

// The Settings charm's pane (spec 9.4) and its other pages, at the right edge of `monitor`. UI thread only.
void OpenPane(HMONITOR monitor, Page page);
void RedrawPane();   // in place, if open: what it shows or the Charms size has changed. The keyboard stays on its item
void ClosePane(bool animate);
bool PaneOpen();
bool PaneTakeForeground();   // false: Windows refused, or it isn't open
bool PaneKept();   // the pane waits for, or under, one of Windows' own panels: Start under it stays too
bool IsInputWindow(HWND w);   // Windows' touch keyboard, emoji panel or input switcher: typing in Start's name box, not leaving it
bool IsSearchWindow(HWND w);   // Windows Search

// The Power menu (power.h), above the pane's Power button.
void OpenPowerMenu();

// Before one of Windows' own panels opens from the pane (Wi-Fi list, Quick Settings, the input switcher): the pane stays
// on screen underneath it, and closes once the user moves on to anything else [U].
void KeepPaneForWindowsPanel();
