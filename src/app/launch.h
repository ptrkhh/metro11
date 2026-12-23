#pragma once
#include <windows.h>
#include <vector>
#include "apps.h"

// Spec 9.5's tap: the app's most recent window comes forward if it has one, else the app is started; splash.h does both.
// Its most recent top-level window, or null. `apps` is the list the window checks compare against.
HWND FindAppWindow(const App& app, const std::vector<App>& apps);
// Restores that window if it is minimized, and brings it forward; never waits for it. No: it is minimized and not ours to
// restore, so the app is to be started. Refused: it stays behind. `name` is for the log.
enum class Switched { No, Refused, Yes };
Switched SwitchTo(HWND window, const std::wstring& name);
// Opens `target` (a shell: path, a URI, a web address) as a double-click would, on a worker thread: the UI thread never
// waits on the shell, because the watchdog kills an app that doesn't answer for 2-3 s while Start is open. What opens
// may take the foreground, also if our window has closed by then. `name` is for the log. If it can't be opened, `notify`
// gets kLaunchFailedMessage with `launch` as its wParam.
void ShellOpen(std::wstring target, std::wstring name, HWND notify = nullptr, WPARAM launch = 0);
inline constexpr UINT kLaunchFailedMessage = WM_APP + 7;

// What a starting app's splash looks at every 50 ms: the foreground window, and windows that weren't on screen before the
// launch. One that was hidden or cloaked then (an app in the tray, a suspended Store app) counts as new when it shows.
std::vector<HWND> WindowsOnScreen();   // sorted; `before`, taken just before the launch. Minimized ones are in it
struct LaunchSight {
    HWND window = nullptr;   // the app's: one that fills the screen if there is one, else the foreground one, else a new one
    bool settled = false;    // it fills the screen (maximizer.h)
    HWND other = nullptr;    // another program's window that has the foreground
    HWND inFront = nullptr;  // the app's window that has it. Both null: ours has it, none, or one that isn't on screen yet
};
// `came`: the last look's `inFront`, or null. While it is on screen it counts as the foreground one, also when the charms
// have the foreground since.
LaunchSight LookForApp(const App& app, const std::vector<App>& apps, const std::vector<HWND>& before, HWND came);
