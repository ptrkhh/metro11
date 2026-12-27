#include "start_layout.h"
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <algorithm>
#include <string_view>
#include "files.h"
#include "json_object.h"
#include "same_text.h"

using namespace winrt::Windows::Data::Json;

namespace {
constexpr const wchar_t* kSizeNames[] = {L"small", L"medium", L"wide", L"large"};   // TileSize's order

struct Pin {
    const wchar_t* name;
    const wchar_t* id;
    TileSize size;
};
constexpr Pin kPins[] = {
    {L"Microsoft Edge", L"MSEdge", TileSize::Wide},
    {L"File Explorer", L"Microsoft.Windows.Explorer", TileSize::Medium},
    {L"Settings", L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel", TileSize::Medium},
    {L"Microsoft Store", L"Microsoft.WindowsStore_8wekyb3d8bbwe!App", TileSize::Medium},
    {L"Photos", L"Microsoft.Windows.Photos_8wekyb3d8bbwe!App", TileSize::Wide},
    {L"Outlook", L"Microsoft.OutlookForWindows_8wekyb3d8bbwe!Microsoft.OutlookforWindows", TileSize::Medium},
    {L"Calendar", L"microsoft.windowscommunicationsapps_8wekyb3d8bbwe!microsoft.windowslive.calendar", TileSize::Medium},
    {L"Terminal", L"Microsoft.WindowsTerminal_8wekyb3d8bbwe!App", TileSize::Medium},
};
}   // namespace

std::string LayoutToJson(const StartLayout& layout) {
    JsonArray groups;
    for (const TileGroup& g : layout.groups) {
        JsonArray tiles;
        for (const Tile& t : g.tiles) {
            JsonObject tile;
            tile.SetNamedValue(L"app", JsonValue::CreateStringValue(t.app));
            tile.SetNamedValue(L"size", JsonValue::CreateStringValue(kSizeNames[int(t.size)]));
            JsonValue live{nullptr};
            if (!t.live.empty() && JsonValue::TryParse(t.live, live)) tile.SetNamedValue(L"live", live);
            if (t.newWindow) tile.SetNamedValue(L"newWindow", JsonValue::CreateBooleanValue(true));
            if (t.liveOff) tile.SetNamedValue(L"liveOff", JsonValue::CreateBooleanValue(true));
            tiles.Append(tile);
        }
        JsonObject group;
        group.SetNamedValue(L"name", JsonValue::CreateStringValue(g.name));
        group.SetNamedValue(L"tiles", tiles);
        groups.Append(group);
    }
    JsonObject o;
    o.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
    o.SetNamedValue(L"groups", groups);
    return winrt::to_string(o.Stringify());
}

std::optional<StartLayout> LayoutFromJson(const std::string& json) {
    const JsonObject o = ParseJsonObject(json);
    if (!o) return std::nullopt;
    StartLayout layout;
    if (!o.HasKey(L"groups")) return layout;
    const IJsonValue groups = o.GetNamedValue(L"groups");
    if (groups.ValueType() != JsonValueType::Array) return std::nullopt;
    for (const IJsonValue& gv : groups.GetArray()) {
        if (gv.ValueType() != JsonValueType::Object) continue;
        const JsonObject g = gv.GetObject();
        TileGroup group;
        if (g.HasKey(L"name") && g.GetNamedValue(L"name").ValueType() == JsonValueType::String)
            group.name = g.GetNamedString(L"name");
        if (g.HasKey(L"tiles") && g.GetNamedValue(L"tiles").ValueType() == JsonValueType::Array) {
            for (const IJsonValue& tv : g.GetNamedArray(L"tiles")) {
                if (tv.ValueType() != JsonValueType::Object) continue;
                const JsonObject t = tv.GetObject();
                if (!t.HasKey(L"app") || t.GetNamedValue(L"app").ValueType() != JsonValueType::String) continue;
                Tile tile{std::wstring(t.GetNamedString(L"app"))};
                if (t.HasKey(L"size") && t.GetNamedValue(L"size").ValueType() == JsonValueType::String)
                    for (int i = 0; i < 4; ++i)
                        if (t.GetNamedString(L"size") == kSizeNames[i]) tile.size = TileSize(i);
                if (t.HasKey(L"live")) tile.live = t.GetNamedValue(L"live").Stringify();
                if (t.HasKey(L"newWindow") && t.GetNamedValue(L"newWindow").ValueType() == JsonValueType::Boolean)
                    tile.newWindow = t.GetNamedBoolean(L"newWindow");
                if (t.HasKey(L"liveOff") && t.GetNamedValue(L"liveOff").ValueType() == JsonValueType::Boolean)
                    tile.liveOff = t.GetNamedBoolean(L"liveOff");
                group.tiles.push_back(std::move(tile));
            }
        }
        layout.groups.push_back(std::move(group));
    }
    return layout;
}

bool HasTiles(const StartLayout& layout) {
    return std::any_of(layout.groups.begin(), layout.groups.end(), [](const TileGroup& g) { return !g.tiles.empty(); });
}

bool TooManyTiles(const StartLayout& layout) {
    size_t count = 0;
    for (const TileGroup& g : layout.groups) count += g.tiles.size();
    return count > kMaxTiles;
}

std::filesystem::path LayoutPath() { return DataDir() / L"start.json"; }

LoadedLayout LoadLayout(const std::filesystem::path& file) {
    const auto text = ReadWholeFile(file);
    if (!text) {
        std::error_code ec;
        if (!std::filesystem::exists(file, ec) && !ec) return {};   // first run
        Log("start: %ls exists but can't be read; using an empty layout", file.c_str());
        return {StartLayout{}, true, true};
    }
    if (const auto l = LayoutFromJson(*text)) return {*l, true};
    std::filesystem::path bad = file;
    bad += L".bad";
    const bool aside = MoveFileExW(file.c_str(), bad.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
    if (aside) Log("start: %ls is broken; set aside as .bad", file.c_str());
    else Log("start: %ls is broken and can't be set aside (error %lu); not saving over it", file.c_str(), GetLastError());
    return {StartLayout{}, true, !aside, true};
}

bool SaveLayout(const std::filesystem::path& file, const StartLayout& layout) {
    return WriteFileAtomic(file, LayoutToJson(layout));
}

bool BackUpLayout(const std::filesystem::path& file, bool replace) {
    std::filesystem::path backup = file;
    backup += L".bak";
    if (CopyFileW(file.c_str(), backup.c_str(), !replace)) {
        Log("start: %ls kept as .bak", file.c_str());
        return true;
    }
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || (error == ERROR_FILE_EXISTS && !replace)) return true;
    Log("start: can't copy %ls to .bak (error %lu), so it isn't saved over", file.c_str(), error);
    return false;
}

StartLayout FirstRunLayout(const std::vector<AppName>& installed) {
    TileGroup group;
    const auto pinned = [&](const std::wstring& id) {
        for (const Tile& t : group.tiles)
            if (SameText(t.app, id)) return true;
        return false;
    };
    for (const Pin& pin : kPins) {
        const AppName* found = nullptr;
        for (const AppName& a : installed)
            if (SameText(a.id, pin.id)) found = &a;
        const std::wstring prefix = std::wstring(pin.name) + L" (";
        for (const AppName& a : installed)
            if (!found && (SameText(a.name, pin.name) || (a.name.size() > prefix.size() && SameText(std::wstring_view(a.name).substr(0, prefix.size()), prefix))))
                found = &a;
        if (found && !pinned(found->id)) group.tiles.push_back({found->id, pin.size});
    }
    group.tiles.push_back({kDesktopTile, TileSize::Wide});
    return {{group}};
}
