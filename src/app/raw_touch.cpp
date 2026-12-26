#include "raw_touch.h"
#include <winternl.h>   // NTSTATUS, which hidpi.h needs
#include <hidusage.h>
#include <hidpi.h>
#include <algorithm>
#include "files.h"

namespace {
struct Slot {   // one contact's part of a report
    USHORT link;
    LONG minX, maxX, minY, maxY;
};
struct Touchscreen {   // what it says about its reports
    HANDLE device = nullptr;
    std::vector<BYTE> preparsed;
    std::vector<Slot> slots;
} g_touchscreen;
ULONG g_toCome = 0;   // of the contacts of the frame under way

PHIDP_PREPARSED_DATA Preparsed() { return reinterpret_cast<PHIDP_PREPARSED_DATA>(g_touchscreen.preparsed.data()); }

bool Learn(HANDLE device) {
    if (g_touchscreen.device == device) return true;
    g_touchscreen = {};
    UINT size = 0;
    GetRawInputDeviceInfoW(device, RIDI_PREPARSEDDATA, nullptr, &size);
    g_touchscreen.preparsed.resize(size);
    HIDP_CAPS caps{};
    if (!size || GetRawInputDeviceInfoW(device, RIDI_PREPARSEDDATA, g_touchscreen.preparsed.data(), &size) != size ||
        HidP_GetCaps(Preparsed(), &caps) != HIDP_STATUS_SUCCESS)
        return false;
    USHORT count = caps.NumberInputValueCaps;
    std::vector<HIDP_VALUE_CAPS> values(count);
    if (!count || HidP_GetValueCaps(HidP_Input, values.data(), &count, Preparsed()) != HIDP_STATUS_SUCCESS) return false;
    const auto is = [](const HIDP_VALUE_CAPS& v, USAGE usage) { return v.UsagePage == HID_USAGE_PAGE_GENERIC && !v.IsRange && v.NotRange.Usage == usage; };
    for (const HIDP_VALUE_CAPS& x : values) {   // each contact has an X and a Y in a collection of its own
        if (!is(x, HID_USAGE_GENERIC_X)) continue;
        const auto y = std::find_if(values.begin(), values.end(), [&](const HIDP_VALUE_CAPS& v) { return is(v, HID_USAGE_GENERIC_Y) && v.LinkCollection == x.LinkCollection; });
        if (y != values.end() && x.LogicalMax > x.LogicalMin && y->LogicalMax > y->LogicalMin)
            g_touchscreen.slots.push_back({x.LinkCollection, x.LogicalMin, x.LogicalMax, y->LogicalMin, y->LogicalMax});
    }
    std::sort(g_touchscreen.slots.begin(), g_touchscreen.slots.end(), [](const Slot& a, const Slot& b) { return a.link < b.link; });   // as in the report
    g_touchscreen.device = device;
    g_toCome = 0;
    Log("touch: the touchscreen reports %zu contacts at a time", g_touchscreen.slots.size());
    return true;
}
}   // namespace

std::vector<Contact> ReadContacts(HRAWINPUT input, HANDLE touchscreen) {
    std::vector<Contact> contacts;
    UINT size = 0;
    GetRawInputData(input, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
    std::vector<BYTE> buffer(size);
    if (!size || GetRawInputData(input, RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size) return contacts;
    auto* raw = reinterpret_cast<RAWINPUT*>(buffer.data());
    if (raw->header.dwType != RIM_TYPEHID || raw->header.hDevice != touchscreen || !Learn(touchscreen)) return contacts;

    const ULONG length = raw->data.hid.dwSizeHid;
    for (DWORD i = 0; i < raw->data.hid.dwCount; ++i) {
        const PCHAR report = reinterpret_cast<PCHAR>(raw->data.hid.bRawData + i * length);
        const auto value = [&](USAGE page, USHORT link, USAGE usage, ULONG& v) {
            return HidP_GetUsageValue(HidP_Input, page, link, usage, &v, Preparsed(), report, length) == HIDP_STATUS_SUCCESS;
        };
        // More fingers than fit into one report take several: the first says how many there are in all, the others 0. What a
        // report holds beyond them isn't valid, and could end a contact that goes on.
        ULONG count = 0;
        if (!value(HID_USAGE_PAGE_DIGITIZER, 0, HID_USAGE_DIGITIZER_CONTACT_COUNT, count)) g_toCome = ULONG(g_touchscreen.slots.size());
        else if (count) g_toCome = count;
        for (const Slot& s : g_touchscreen.slots) {
            ULONG x = 0, y = 0, id = 0, usageCount = 16;
            USAGE usages[16];
            if (!g_toCome) break;
            if (!value(HID_USAGE_PAGE_GENERIC, s.link, HID_USAGE_GENERIC_X, x) || !value(HID_USAGE_PAGE_GENERIC, s.link, HID_USAGE_GENERIC_Y, y) ||
                !value(HID_USAGE_PAGE_DIGITIZER, s.link, HID_USAGE_DIGITIZER_CONTACT_IDENTIFIER, id))
                continue;   // a slot of another kind of report
            --g_toCome;
            if (HidP_GetUsages(HidP_Input, HID_USAGE_PAGE_DIGITIZER, s.link, usages, &usageCount, Preparsed(), report, length) != HIDP_STATUS_SUCCESS) usageCount = 0;
            const bool down = std::find(usages, usages + usageCount, HID_USAGE_DIGITIZER_TIP_SWITCH) != usages + usageCount;
            contacts.push_back({id, float(LONG(x) - s.minX) / float(s.maxX - s.minX), float(LONG(y) - s.minY) / float(s.maxY - s.minY), down});
        }
    }
    return contacts;
}
