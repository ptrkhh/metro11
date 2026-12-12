#pragma once
#include <windows.h>

// Windows' own power actions (spec 9.4). Sleep: on a Modern Standby PC, turning the display off is Windows' own
// Sleep, lock included (probe, 2026-12-11); other PCs suspend. `window`: one of ours, to post the display-off to.
void PowerSleep(HWND window);
// Shut down or restart, installing pending updates first, as Windows' own do.
void PowerOff(bool restart);
