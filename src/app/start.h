#pragma once
#include <windows.h>
#include <functional>
#include <optional>
#include <string>
#include "apps.h"
#include "start_layout.h"

// The Start screen (spec 9.5): full screen on one monitor, over the taskbar, at Windows' scale times the tray's Start
// size. UI thread only.
void StartToggle(HMONITOR monitor);   // open on `monitor`, or back to the last app if open
void StartKey();                      // Win, pressed alone (keys.h): StartToggle, or it closes Windows' own Start, or its Search over ours
void OpenStart(HMONITOR monitor);
// animate false: at once, with a starting app's splash (CloseEverything in app.h), or what is left of it as it goes out (card.cpp)
void CloseStart(bool animate);
bool StartOpen();
bool StartPressed();                  // a pointer is down on it
void RedrawStart();                   // in place, if open: what it shows has changed. The keyboard stays on its tile
void RelayoutStart();                 // if open: its monitor rotated, changed or went away (spec 11), or the Start size changed
void StartLostForeground();           // a menu of Start's lost it to a window that isn't ours: as if Start itself had
void StartForeground(HWND window);    // another window took the foreground (the mode's hook in edges.cpp)
void ForgetSearch();                  // what comes forward now wasn't opened from Windows Search, as after a press on Start
void OnAppsChanged();                 // kAppsMessage: the app list or its icons arrived
void WarmStart(HWND app);             // mode start: load the layout, ask for the app list
void RefreshStartApps();              // RefreshApps with the pinned apps. Only once the mode has started
void SortAllApps(bool byDate);        // the choice is saved, and All Apps begins from its start again
void OpenTile(TileRef tile);          // as a tap on it, but its app's notifications stay; nothing if it isn't shown any more
// "Open new window" in the menu of `tile`, or without one of the row of `app`: as a tap on it, but never to a window that is open.
void OpenNewWindow(const std::wstring& app, std::optional<TileRef> tile);
// For an app's menu: `open` opens something in another app, `by` (an Apps folder ID), and Start closes. The tile the menu was
// at, or without one the row of `app`, flips to the splash of `by`; `open` gets that splash, see OpenSplash. If one of them
// isn't there any more, `open` runs without a splash.
void OpenBehindFlip(const std::wstring& app, std::optional<TileRef> tile, const wchar_t* by,
                    const std::function<void(HWND splash, WPARAM launch)>& open);
// "Open file location" in an app's menu, at `tile` or else its row, see launch.h. Start closes once the app's file is found,
// and that is behind the flip; if it isn't found, a notification says so.
void ShowAppFolder(const App& app, std::optional<TileRef> tile);
// "Run as administrator" in an app's menu, see launch.h. Start stays open while Windows asks, and closes once the app has
// started. A notification says when it can't be, or while an earlier question is still open.
void RunAppAsAdmin(const App& app);
bool ImportStartLayout(StartLayout layout);   // see ReplaceLayout; its apps' icons follow. Only while the mode is on
