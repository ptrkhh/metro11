#include "settings.h"
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <format>
#include <string>
#include <tuple>
#include <utility>
#include "files.h"
#include "json_object.h"

using namespace winrt::Windows::Data::Json;

std::string SettingsToJson(const Settings& s) {
    JsonObject o;
    o.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
    o.SetNamedValue(L"mode", JsonValue::CreateBooleanValue(s.mode));
    JsonArray exclusions;
    for (const auto& e : s.maximizeExclusions) exclusions.Append(JsonValue::CreateStringValue(e));
    o.SetNamedValue(L"maximizeExclusions", exclusions);
    o.SetNamedValue(L"sideStripDip", JsonValue::CreateNumberValue(s.sideStripDip));
    o.SetNamedValue(L"cornerDip", JsonValue::CreateNumberValue(s.cornerDip));
    for (const auto [key, scale] : {std::pair{L"charmsScale", s.charmsScale}, std::pair{L"startScale", s.startScale}, std::pair{L"switcherScale", s.switcherScale}})
        o.SetNamedValue(key, JsonValue::CreateNumberValue(std::stod(std::format("{}", scale))));   // via the float's shortest text, so the file says 1.2, not the double 1.2000000476837158
    o.SetNamedValue(L"startBackground", JsonValue::CreateStringValue(HexColor(s.startBackground)));
    o.SetNamedValue(L"startAccent", JsonValue::CreateStringValue(HexColor(s.startAccent)));
    o.SetNamedValue(L"startWallpaper", JsonValue::CreateBooleanValue(s.startWallpaper));
    o.SetNamedValue(L"appsByDate", JsonValue::CreateBooleanValue(s.appsByDate));
    o.SetNamedValue(L"hideTaskbar", JsonValue::CreateBooleanValue(s.hideTaskbar));
    o.SetNamedValue(L"clockNumbers", JsonValue::CreateBooleanValue(s.clockNumbers));
    o.SetNamedValue(L"clearNotesOnOpen", JsonValue::CreateBooleanValue(s.clearNotesOnOpen));
    return winrt::to_string(o.Stringify());
}

std::optional<Settings> SettingsFromJson(const std::string& json) {
    const JsonObject o = ParseJsonObject(json);
    if (!o) return std::nullopt;
    Settings s;
    if (o.HasKey(L"mode")) {
        const IJsonValue v = o.GetNamedValue(L"mode");
        if (v.ValueType() != JsonValueType::Boolean) return std::nullopt;
        s.mode = v.GetBoolean();
    }
    if (o.HasKey(L"maximizeExclusions")) {
        const IJsonValue v = o.GetNamedValue(L"maximizeExclusions");
        if (v.ValueType() != JsonValueType::Array) return std::nullopt;
        for (const IJsonValue& e : v.GetArray())
            if (e.ValueType() == JsonValueType::String) s.maximizeExclusions.emplace_back(e.GetString());
    }
    for (const auto [key, dip, most] : {std::tuple{L"rightStripDip", &s.sideStripDip, 16.0}, std::tuple{L"sideStripDip", &s.sideStripDip, 16.0}, std::tuple{L"cornerDip", &s.cornerDip, 64.0}}) {   // the first: an old file's
        if (!o.HasKey(key)) continue;
        const IJsonValue v = o.GetNamedValue(key);
        if (v.ValueType() != JsonValueType::Number) return std::nullopt;
        if (const double n = v.GetNumber(); n >= 1 && n <= most) *dip = float(n);   // other numbers: the default
    }
    for (const auto [key, scale, least] : {std::tuple{L"charmsScale", &s.charmsScale, 1.0}, std::tuple{L"startScale", &s.startScale, 0.8}, std::tuple{L"switcherScale", &s.switcherScale, 1.0}}) {
        if (!o.HasKey(key)) continue;
        const IJsonValue v = o.GetNamedValue(key);
        if (v.ValueType() != JsonValueType::Number) return std::nullopt;
        if (const double n = v.GetNumber(); n >= least && n <= 1.4) *scale = float(n);   // what the tray offers: larger overflows small or portrait screens
    }
    for (const auto [key, color] : {std::pair{L"startBackground", &s.startBackground}, std::pair{L"startAccent", &s.startAccent}}) {
        if (!o.HasKey(key)) continue;
        const IJsonValue v = o.GetNamedValue(key);
        if (v.ValueType() != JsonValueType::String) return std::nullopt;
        if (const auto c = ParseHexColor(v.GetString())) *color = *c;   // other text: the default
    }
    for (const auto [key, on] : {std::pair{L"startWallpaper", &s.startWallpaper}, std::pair{L"appsByDate", &s.appsByDate}, std::pair{L"hideTaskbar", &s.hideTaskbar}, std::pair{L"batteryPercent", &s.clockNumbers}, std::pair{L"clockNumbers", &s.clockNumbers}, std::pair{L"clearNotesOnOpen", &s.clearNotesOnOpen}}) {   // "batteryPercent": an old file's
        if (!o.HasKey(key)) continue;
        const IJsonValue v = o.GetNamedValue(key);
        if (v.ValueType() != JsonValueType::Boolean) return std::nullopt;
        *on = v.GetBoolean();
    }
    return s;
}

std::filesystem::path SettingsPath() { return DataDir() / L"settings.json"; }

LoadedSettings LoadSettings(const std::filesystem::path& file) {
    const auto text = ReadWholeFile(file);
    if (!text) {
        std::error_code ec;
        if (!std::filesystem::exists(file, ec) && !ec) return {};   // first run
        // It's there but unreadable (locked?). Don't call it a first run: the caller would save defaults over it.
        Log("settings: %ls exists but can't be read; using defaults", file.c_str());
        return {Settings{}, true, true};
    }
    if (const auto s = SettingsFromJson(*text)) return {*s, true};
    std::filesystem::path bad = file;
    bad += L".bad";
    const bool aside = MoveFileExW(file.c_str(), bad.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
    if (aside) Log("settings: %ls is broken; set aside as .bad, using defaults", file.c_str());
    else Log("settings: %ls is broken and can't be set aside (error %lu); not saving over it", file.c_str(), GetLastError());
    return {Settings{}, true, !aside, true};
}

bool SaveSettings(const std::filesystem::path& file, const Settings& s) {
    return WriteFileAtomic(file, SettingsToJson(s));
}
