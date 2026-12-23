#pragma once
#include <functional>
#include "settings.h"

inline constexpr wchar_t kAppWindowClass[] = L"metro11-app";   // the watchdog finds the app's window by this class

// The app: hidden window, tray icon, Windows 8 mode. Returns 0 when the user quits.
int RunApp();

// Turns Windows 8 mode on or off and saves the choice (tray menu; Settings pane). UI thread only.
void SetMode(bool on);

// The settings in memory (UI thread). ChangeSettings changes them and saves the file; see app.cpp.
const Settings& CurrentSettings();
void ChangeSettings(const std::function<void(Settings&)>& change);

void NotifyStart(const wchar_t* text, const wchar_t* title = L"Start layout");   // a Windows notification. Never waits
