#include "raw_touch.h"
#include <winternl.h>   // NTSTATUS, which hidpi.h needs
#include <hidusage.h>
#include <hidpi.h>
#include <algorithm>
#include "files.h"

namespace {
struct Slot {   // one contact's part of a report
    USHORT link;
    bool confidence;   // it says whether the contact is a finger, not a palm
    LONG minX, maxX, minY, maxY;
};
struct Touchscreen {   // what it says about its reports
    HANDLE device = nullptr;
    std::vector<BYTE> preparsed;
    std::vector<Slot> slots;   // none: it couldn't be read
} g_touchscreen;
ULONG g_toCome = 0;   // of the contacts of the frame under way

PHIDP_PREPARSED_DATA Preparsed() { return reinterpret_cast<PHIDP_PREPARSED_DATA>(g_touchscreen.preparsed.data()); }

constexpr USAGE kConfidence = 0x47;   // hidusage.h has no name for it

bool ReadSlots() {
    HIDP_CAPS caps{};
    if (HidP_GetCaps(Preparsed(), &caps) != HIDP_STATUS_SUCCESS || !caps.NumberInputValueCaps || !caps.NumberInputButtonCaps) return false;
    USHORT count = caps.NumberInputValueCaps, buttonCount = caps.NumberInputButtonCaps;
    std::vector<HIDP_VALUE_CAPS> values(count);
    std::vector<HIDP_BUTTON_CAPS> buttons(buttonCount);
    if (HidP_GetValueCaps(HidP_Input, values.data(), &count, Preparsed()) != HIDP_STATUS_SUCCESS ||
        HidP_GetButtonCaps(HidP_Input, buttons.data(), &buttonCount, Preparsed()) != HIDP_STATUS_SUCCESS)
        return false;
    const auto is = [](const HIDP_VALUE_CAPS& v, USAGE usage) { return v.UsagePage == HID_USAGE_PAGE_GENERIC && !v.IsRange && v.NotRange.Usage == usage; };
    for (const HIDP_VALUE_CAPS& x : values) {   // each contact has an X and a Y in a collection of its own
        if (!is(x, HID_USAGE_GENERIC_X)) continue;
        const auto y = std::find_if(values.begin(), values.end(), [&](const HIDP_VALUE_CAPS& v) { return is(v, HID_USAGE_GENERIC_Y) && v.LinkCollection == x.LinkCollection; });
        if (y == values.end() || x.LogicalMax <= x.LogicalMin || y->LogicalMax <= y->LogicalMin) continue;
        const bool confidence = std::any_of(buttons.begin(), buttons.end(), [&](const HIDP_BUTTON_CAPS& b) {
            return b.UsagePage == HID_USAGE_PAGE_DIGITIZER && b.LinkCollection == x.LinkCollection &&
                   (b.IsRange ? b.Range.UsageMin <= kConfidence && kConfidence <= b.Range.UsageMax : b.NotRange.Usage == kConfidence);
        });
        g_touchscreen.slots.push_back({x.LinkCollection, confidence, x.LogicalMin, x.LogicalMax, y->LogicalMin, y->LogicalMax});
    }
    std::sort(g_touchscreen.slots.begin(), g_touchscreen.slots.end(), [](const Slot& a, const Slot& b) { return a.link < b.link; });   // as in the report
    return !g_touchscreen.slots.empty();
}

bool Learn(HANDLE device) {   // once for each, also if it fails: this is asked with every report
    if (g_touchscreen.device == device) return !g_touchscreen.slots.empty();
    g_touchscreen = {device};
    g_toCome = 0;
    UINT size = 0;
    GetRawInputDeviceInfoW(device, RIDI_PREPARSEDDATA, nullptr, &size);
    g_touchscreen.preparsed.resize(size);
    if (!size || GetRawInputDeviceInfoW(device, RIDI_PREPARSEDDATA, g_touchscreen.preparsed.data(), &size) != size || !ReadSlots()) {
        Log("touch: the touchscreen's reports can't be read, so there is no swipe from the top edge");
        return false;
    }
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
            const auto has = [&](USAGE usage) { return std::find(usages, usages + usageCount, usage) != usages + usageCount; };
            const bool down = has(HID_USAGE_DIGITIZER_TIP_SWITCH);
            if (down && s.confidence && !has(kConfidence)) continue;   // a palm. An end counts all the same: it may say nothing else
            contacts.push_back({id, float(LONG(x) - s.minX) / float(s.maxX - s.minX), float(LONG(y) - s.minY) / float(s.maxY - s.minY), down});
        }
    }
    return contacts;
}
