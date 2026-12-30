#pragma once
#include <windows.h>

enum class Page { Settings, About, Personalize, Options };

// The Settings charm's pane (spec 9.4) and its other pages, at the right edge of `monitor`. UI thread only.
void OpenPane(HMONITOR monitor, Page page);
void RedrawPane();   // in place, if open: what it shows or the Charms size has changed. The keyboard stays on its item
void PollPane();     // every ~50 ms: the volume, the brightness, the network and the language, as they are changed in Windows' panels
void ClosePane(bool animate);
bool PaneOpen();
bool PaneTakeForeground();   // false: Windows refused, or it isn't open
bool PaneKept();   // the pane waits for, or under, one of Windows' own panels: Start under it stays too
// Windows' own panels: Quick Settings, the Wi-Fi and second screen lists (ShellHost), Notification Center (ShellExperienceHost), the
// input switcher, touch keyboard and emoji panel (TextInputHost). The probe on the 2-in-1 saw the first two.
bool IsWindowsPanel(HWND w);
bool IsSearchWindow(HWND w);   // Windows Search
bool IsClickToDo(HWND w);
bool IsWindowsStart(HWND w);   // Windows 11's own Start

// The Power menu (power.h), above the pane's Power button.
void OpenPowerMenu();

// Before one of Windows' own panels opens from the pane (Wi-Fi list, Quick Settings, second screen, input switcher): the pane stays
// on screen underneath it, and closes once the user moves on to anything else [U].
void KeepPaneForWindowsPanel();
