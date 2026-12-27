#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Start's tiles (spec 9.5): named groups of static tiles, in order. layout_edit.h changes them.
enum class TileSize { Small, Medium, Wide, Large };

struct Tile {
    std::wstring app;                   // the Apps folder ID (shell:AppsFolder\<app>), or kDesktopTile
    TileSize size = TileSize::Medium;
    std::wstring live;                  // a future live-tile plugin's data, kept as JSON text; empty when none [U seam]
    bool newWindow = false;             // a tap always opens a new window [U]
    bool liveOff = false;               // shows no notifications [U]
    bool operator==(const Tile&) const = default;
};

struct TileGroup {
    std::wstring name;                  // empty: unnamed
    std::vector<Tile> tiles;
    bool operator==(const TileGroup&) const = default;
};

struct StartLayout {
    std::vector<TileGroup> groups;
    bool operator==(const StartLayout&) const = default;
};

struct TileRef {   // a tile's place in a StartLayout
    size_t group = 0, tile = 0;
    bool operator==(const TileRef&) const = default;
};

inline constexpr wchar_t kDesktopTile[] = L"metro11.desktop";   // our own tile: shows the desktop, like Win+D

// start.json: {"version":1,"groups":[{"name":"","tiles":[{"app":"MSEdge","size":"wide"},
//              {"app":"...","size":"medium","live":{...},"newWindow":true,"liveOff":true}]}]}
// "newWindow" and "liveOff" are written only when true.
std::string LayoutToJson(const StartLayout& layout);
// nullopt if the text isn't a JSON object or "groups" isn't an array. Groups that aren't objects, and tiles without an
// "app" string, are skipped; an unknown size is medium; other keys are ignored.
std::optional<StartLayout> LayoutFromJson(const std::string& json);
bool HasTiles(const StartLayout& layout);   // at least one, of an installed app or not
inline constexpr size_t kMaxTiles = 2000;   // each one shown is drawn, and keeps its picture in memory [C]
bool TooManyTiles(const StartLayout& layout);   // more than that in all its groups, installed or not

std::filesystem::path LayoutPath();   // DataDir()\start.json

struct LoadedLayout {
    StartLayout layout;
    bool existed = false;      // false on the first run
    bool unreadable = false;   // there, but it couldn't be read, or set aside when broken (locked?): don't save over it
    bool broken = false;       // it didn't parse, so it was set aside as <file>.bad (unless `unreadable`)
};
// As LoadSettings: missing gives existed = false; broken is renamed to <file>.bad; unreadable is left alone.
LoadedLayout LoadLayout(const std::filesystem::path& file);
bool SaveLayout(const std::filesystem::path& file, const StartLayout& layout);
// Before a save: copies `file` to <file>.bak. One that is there already stays, unless `replace`.
// True also if there is no file. False: it couldn't be copied, so a save could lose it.
bool BackUpLayout(const std::filesystem::path& file, bool replace);

struct AppName {
    std::wstring id, name;   // an installed app: its Apps folder ID and display name
};
// The first run's layout (spec 9.5): whichever of Edge, File Explorer, Settings, Store, Photos, Outlook, Calendar and
// Terminal are installed, matched by known ID, else by name ("Outlook" also matches "Outlook (...)"), then Desktop.
StartLayout FirstRunLayout(const std::vector<AppName>& installed);
