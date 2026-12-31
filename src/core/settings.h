#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include "edge_geometry.h"
#include "start_palette.h"

struct Settings {
    bool mode = true;                               // Windows 8 mode on
    std::vector<std::wstring> maximizeExclusions;   // exe names forced maximize leaves alone, e.g. L"vlc.exe"
    float sideStripDip = kSideStripDip;             // the width of the touch strips at the left and the right edge; the tray menu sets it [U]
    float cornerDip = kCornerDip;                   // so far along the edge from a corner counts as in it, for the mouse ("Corner size") [U]
    float charmsScale = 1.0f;                       // our charms, pane and menus drawn larger than Windows' scale [U]
    uint32_t startBackground = kStartSchemes[kDefaultScheme].background;   // Personalize [U], 0xFFRRGGBB
    uint32_t startAccent = kStartSchemes[kDefaultScheme].accent;           // Personalize [U]
    bool startWallpaper = false;   // Start shows the desktop wallpaper behind the tiles [U]
    float startScale = 1.0f;       // Start drawn larger or smaller than Windows' scale (tray "Start size") [U]
    float switcherScale = 1.0f;    // the switcher drawn larger than Windows' scale ("Switcher size") [U]
    bool appsByDate = false;       // All Apps sorted by date installed, not by name
    bool hideTaskbar = false;      // no taskbar at all while the mode is on ("Hide the taskbar") [U]
    bool clockNumbers = false;     // below the clock box's symbols: the network's speed, the battery's percentage ("Battery % and network speed") [U]
    bool clearNotesOnOpen = false; // opening a tile clears its app's notifications ("Clear notifications when opening a tile") [U]
    bool operator==(const Settings&) const = default;
};

// settings.json: {"version":1,"mode":true,"maximizeExclusions":["vlc.exe"],"sideStripDip":4,"cornerDip":24,"charmsScale":1,
//                 "startBackground":"#180052","startAccent":"#4617B4","startWallpaper":false,"startScale":1,
//                 "switcherScale":1,"appsByDate":false,"hideTaskbar":false,"clockNumbers":false,"clearNotesOnOpen":false}
std::string SettingsToJson(const Settings& s);
// nullopt if the text isn't a JSON object, or a known key has the wrong type. Missing keys keep their defaults; other
// keys are ignored, an old file's "tilesOpenNewWindow" too. Its "rightStripDip" counts if there is no "sideStripDip" yet,
// and its "batteryPercent" if there is no "clockNumbers".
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
// with existed = broken = true. If it can't be renamed, unreadable = true too: don't save over the only copy.
// One that exists but can't be read gives defaults with existed = unreadable = true and is left where it is.
LoadedSettings LoadSettings(const std::filesystem::path& file);
bool SaveSettings(const std::filesystem::path& file, const Settings& s);
