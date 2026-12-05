#pragma once

inline constexpr wchar_t kAppWindowClass[] = L"metro11-app";   // the watchdog finds the app's window by this class

// The app: hidden window, tray icon, Windows 8 mode. Returns 0 when the user quits.
int RunApp();
