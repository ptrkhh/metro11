#pragma once
#include <windows.h>
#include <cstdint>
#include <vector>
#include "tray_icons.h"

// Receives what running programs tell Explorer of their notification-area icons, on a thread of its own: no program ever
// waits for our UI thread. An invisible window of the taskbar's class gets it and passes all of it on, so Explorer has the
// icons too. It is only there while Explorer's taskbar is. All below: UI thread only.
// Posted to the app's window. wParam 0: something that can be seen changed; never a second one before IconsNow. 1: the programs
// were asked for their icons, as Explorer has missed some; ours, which isn't asked, may be one.
inline constexpr UINT kIconsMessage = WM_APP + 13;
void StartTrayHost(HWND app);
void StopTrayHost();                                 // while Explorer hangs: 4 s at most, and 0.06 s for each program that waits for it
std::vector<TrayIcon> IconsNow();                    // those to show
struct IconPlace {
    uint32_t window, id;
    GUID guid;
    RECT px;
};
void SetIconPlaces(std::vector<IconPlace> places);   // where they are on the screen: programs ask. Kept until the next call
// Tells the program, as Explorer would. False: it has gone, or Windows refused.
bool ClickIcon(const TrayIcon& icon, IconClick click, POINT at);
