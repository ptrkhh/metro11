#pragma once
#include <windows.h>
#include <vector>
#include "menu.h"

// Windows' own power actions (spec 9.4). Sleep: on a Modern Standby PC, turning the display off is Windows' own
// Sleep, lock included (probe, 2026-12-11); other PCs suspend. `window`: one of ours, to post the display-off to.
void PowerSleep(HWND window);
void PowerHibernate();
// Shut down or restart, installing pending updates first, as Windows' own do.
void PowerOff(bool restart);
// The Power menu's items, Windows 8.1's order: Sleep, Hibernate if Windows' own menu has it, Shut down, Restart. Each closes
// everything of ours first.
std::vector<MenuItem> PowerMenu(HWND window);
// The account menu's Lock and Sign out; they close everything of ours first too.
void PowerLock();
void PowerSignOut();   // the mode's settings stay, as for any sign-out [U]
