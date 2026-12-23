#pragma once
#include <windows.h>
#include <vector>
#include "apps.h"

// Spec 9.5's tap: the app's most recent window comes forward if it has one; otherwise the app starts, unelevated,
// through shell:AppsFolder\<id> on a worker thread. `apps` is the list the window checks compare against.
void LaunchOrSwitch(const App& app, const std::vector<App>& apps);
HWND FindAppWindow(const App& app, const std::vector<App>& apps);   // its most recent top-level window, or null
