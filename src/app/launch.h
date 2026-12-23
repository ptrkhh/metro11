#pragma once
#include <windows.h>
#include <vector>
#include "apps.h"

// Spec 9.5's tap: the app's most recent window comes forward if it has one; otherwise the app starts, unelevated,
// through shell:AppsFolder\<id> on a worker thread. `apps` is the list the window checks compare against.
// With `newWindow` it never looks for a window and always starts the app.
void LaunchOrSwitch(const App& app, const std::vector<App>& apps, bool newWindow);
HWND FindAppWindow(const App& app, const std::vector<App>& apps);   // its most recent top-level window, or null
// Opens `target` (a shell: path, a URI, a web address) as a double-click would, on a worker thread: the UI thread never
// waits on the shell, because the watchdog kills an app that doesn't answer for 2-3 s while Start is open. What opens
// may take the foreground, also if our window has closed by then. `name` is for the log.
void ShellOpen(std::wstring target, std::wstring name);
