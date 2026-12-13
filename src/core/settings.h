#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include "edge_geometry.h"

struct Settings {
    bool mode = true;                               // Windows 8 mode on
    std::vector<std::wstring> maximizeExclusions;   // exe names forced maximize leaves alone, e.g. L"vlc.exe"
    float rightStripDip = kRightStripDip;           // the right edge strip's width; the tray menu sets it [U]
    float charmsScale = 1.0f;                       // our charms, pane and menus drawn larger than Windows' scale [U]
    bool operator==(const Settings&) const = default;
};

// settings.json: {"version":1,"mode":true,"maximizeExclusions":["vlc.exe"],"rightStripDip":4,"charmsScale":1}
std::string SettingsToJson(const Settings& s);
// nullopt if the text isn't a JSON object, or a known key has the wrong type. Missing keys keep their defaults.
std::optional<Settings> SettingsFromJson(const std::string& json);

std::filesystem::path SettingsPath();   // DataDir()\settings.json

struct LoadedSettings {
    Settings settings;
    bool existed = false;      // false on the first run
    bool unreadable = false;   // there, but it couldn't be read (locked?): don't save over it
    bool broken = false;       // it didn't parse, so it was set aside as <file>.bad
    bool Parsed() const { return existed && !unreadable && !broken; }   // read and understood
};
// A missing file gives defaults with existed = false. A broken one is renamed to <file>.bad and gives defaults
// with existed = broken = true.
// One that exists but can't be read gives defaults with existed = unreadable = true and is left where it is.
LoadedSettings LoadSettings(const std::filesystem::path& file);
bool SaveSettings(const std::filesystem::path& file, const Settings& s);
