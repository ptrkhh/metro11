#pragma once
#include <windows.h>

// The switcher's strip (spec 9.6): down the left edge a live picture of every open window but the one in front, the last used
// first, and Start at the bottom. Which there are, and in what order, is settled as it opens; what closes goes, what opens
// comes last. UI thread only.
void OpenSwitcher(HMONITOR monitor);   // nothing if it is open, or no other window is
// It gives the foreground back if it has it. animate false: at once, also when it is sliding out already (mode exit, display
// change).
void CloseSwitcher(bool animate);
bool SwitcherOpen();                    // not once it is on its way out
void SwitcherForeground(HWND window);   // another window took the foreground (the mode's hook in edges.cpp)
void WarmSwitcher();                    // mode start: its windows, and what it says once per start of the mode it may say again
