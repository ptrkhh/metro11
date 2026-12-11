#pragma once
#include <windows.h>

inline constexpr UINT kKeysMessage = WM_APP + 2;   // posted to the app's window; wParam: a Shortcut
enum class Shortcut : WPARAM { Charms = 1, Settings = 2 };

// While Windows 8 mode is on, Win+C (charms) and Win+I (Settings charm) come to `target` as kKeysMessage instead
// of going to Windows (spec 9.3). A low-level keyboard hook on a thread of its own, so a busy UI thread never
// delays anyone's typing. Keys meant for an elevated app never reach it: the spec's known limit.
void StartKeys(HWND target);
void StopKeys();
