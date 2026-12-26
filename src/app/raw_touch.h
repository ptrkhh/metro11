#pragma once
#include <windows.h>
#include <vector>

// What a touchscreen reports itself (Raw Input, HID), also of the touches that Windows keeps from every window. UI thread only.
struct Contact {
    UINT32 id;
    float x, y;   // 0 to 1 across the touchscreen as it is built in (OnMonitor in edge_geometry.h)
    bool down;    // false: it has just ended
    bool palm;    // the touchscreen takes it for one, which can change while it is down. Never of an end
};
// The contacts in a WM_INPUT's report. None if it isn't from `touchscreen` (POINTER_DEVICE_INFO's device): the reports of two
// must not be mixed, as one can take several for all the fingers.
std::vector<Contact> ReadContacts(HRAWINPUT input, HANDLE touchscreen);
