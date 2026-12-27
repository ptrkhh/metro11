#pragma once
#include <windows.h>
#include <optional>
#include <string>
#include "look.h"

// Values the charms show (spec 9.4), read when they open.
std::wstring TimeText();   // "10:42": the user's format without AM/PM, as Windows 8.1's clock box showed it
std::wstring DayText();    // "Thursday"
std::wstring DateText();   // "December 11", in the user's month-day order

struct Network {
    bool connected = false, wifi = false;
    bool internet = false;   // false too while a network asks to sign in first
    std::wstring name;   // the Wi-Fi network, or the connection's profile name
};
Network GetNetwork();   // needs no location permission (probe, 2026-12-11)
inline wchar_t NetworkGlyph(const Network& n) {
    if (!n.connected) return glyph::kNoNetwork;
    return n.wifi ? n.internet ? glyph::kWifi : glyph::kWifiLimited : n.internet ? glyph::kEthernet : glyph::kEthernetLimited;
}

struct Battery {
    bool present = false;
    int percent = 0;
    bool plugged = false;   // on the charger, also when it is full
};
Battery GetBattery();

struct Volume {
    int percent = 0;
    bool muted = false;
};
std::optional<Volume> GetVolume();          // the default output; nullopt if there is none
std::wstring InputLanguage(HWND window);    // "ENG": the keyboard language of window's thread, as Windows 8 showed it
