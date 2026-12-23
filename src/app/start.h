#pragma once
#include <windows.h>
#include <string>
#include "start_layout.h"

// The Start screen (spec 9.5): full screen on one monitor, over the taskbar, at Windows' scale times the tray's Start
// size. UI thread only.
void StartToggle(HMONITOR monitor);   // open on `monitor`, or back to the last app if open
void OpenStart(HMONITOR monitor);
// animate false: at once, with a starting app's splash (mode exit, size change, Explorer's restart, Lock and Power)
void CloseStart(bool animate);
bool StartOpen();
bool StartPressed();                  // a pointer is down on it
void RedrawStart();                   // in place, if open: what it shows has changed. The keyboard stays on its tile
void RelayoutStart();                 // if open: its monitor rotated, changed or went away (spec 11)
void StartLostForeground();           // a menu of Start's lost it to a window that isn't ours: as if Start itself had
void StartForeground(HWND window);    // another window took the foreground (the mode's hook in edges.cpp)
void OnAppsChanged();                 // kAppsMessage: the app list or its icons arrived
void WarmStart(HWND app);             // mode start: load the layout, ask for the app list
void RefreshStartApps();              // RefreshApps with the pinned apps. Only once the mode has started
void SortAllApps(bool byDate);        // the choice is saved, and All Apps begins from its start again
// "Open file location" in the menu of the app called `name`, see launch.h. Start closes once its file is found; if it isn't,
// a notification says so.
void ShowAppFolder(const std::wstring& file, const std::wstring& name);
// "Run as administrator" in an app's menu, see launch.h. Start stays open while Windows asks, and closes once the app has
// started. A notification says when it can't be, or while an earlier question is still open.
void RunAppAsAdmin(const std::wstring& id, const std::wstring& name);
bool ImportStartLayout(StartLayout layout);   // see ReplaceLayout; its apps' icons follow. Only while the mode is on
