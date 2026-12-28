#pragma once
#include <windows.h>

// Windows opens Search, Notification Center and its other panels on the main monitor, whatever has the foreground, and each
// where it was last put. So one that is asked for on another monitor is moved there as it comes to the front, and back as it
// has closed: Win+S and the like find it where Windows has it. UI thread only.
void PanelTo(HMONITOR monitor);        // right before Windows is asked for one: the next that comes, within 3 s, belongs there
void PanelForeground(HWND window);     // another window took the foreground, before anyone looks where that is
void PollPanels();                     // every ~50 ms: one that has closed goes back
void PutPanelBack();                   // at once: the mode ends, or the display changes
HMONITOR PanelMonitor(HWND window);    // where a panel is, or is on its way to
