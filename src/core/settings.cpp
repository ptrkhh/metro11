#include "settings.h"
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include "files.h"

using namespace winrt::Windows::Data::Json;

std::string SettingsToJson(const Settings& s) {
    JsonObject o;
    o.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
    o.SetNamedValue(L"mode", JsonValue::CreateBooleanValue(s.mode));
    JsonArray exclusions;
    for (const auto& e : s.maximizeExclusions) exclusions.Append(JsonValue::CreateStringValue(e));
    o.SetNamedValue(L"maximizeExclusions", exclusions);
    o.SetNamedValue(L"rightStripDip", JsonValue::CreateNumberValue(s.rightStripDip));
    // via the float's shortest text, so the file says 1.2, not the double 1.2000000476837158
    o.SetNamedValue(L"charmsScale", JsonValue::CreateNumberValue(std::stod(std::format("{}", s.charmsScale))));
    o.SetNamedValue(L"startBackground", JsonValue::CreateStringValue(HexColor(s.startBackground)));
    o.SetNamedValue(L"startAccent", JsonValue::CreateStringValue(HexColor(s.startAccent)));
    o.SetNamedValue(L"startWallpaper", JsonValue::CreateBooleanValue(s.startWallpaper));
    o.SetNamedValue(L"startScale", JsonValue::CreateNumberValue(std::stod(std::format("{}", s.startScale))));
    o.SetNamedValue(L"tilesOpenNewWindow", JsonValue::CreateBooleanValue(s.tilesOpenNewWindow));
    return winrt::to_string(o.Stringify());
}

std::optional<Settings> SettingsFromJson(const std::string& json) {
    std::string_view text = json;
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);   // a UTF-8 BOM would make TryParse fail
    JsonObject o{nullptr};
    if (!JsonObject::TryParse(winrt::to_hstring(text), o)) return std::nullopt;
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
    if (o.HasKey(L"rightStripDip")) {
        const IJsonValue v = o.GetNamedValue(L"rightStripDip");
        if (v.ValueType() != JsonValueType::Number) return std::nullopt;
        const double dip = v.GetNumber();
        if (dip >= 1 && dip <= 16) s.rightStripDip = float(dip);   // other numbers: the default
    }
    if (o.HasKey(L"charmsScale")) {
        const IJsonValue v = o.GetNamedValue(L"charmsScale");
        if (v.ValueType() != JsonValueType::Number) return std::nullopt;
        const double scale = v.GetNumber();
        if (scale >= 1 && scale <= 1.4) s.charmsScale = float(scale);   // 1-1.4, what the tray offers: larger overflows small or portrait screens
    }
    for (const auto [key, color] : {std::pair{L"startBackground", &s.startBackground}, std::pair{L"startAccent", &s.startAccent}}) {
        if (!o.HasKey(key)) continue;
        const IJsonValue v = o.GetNamedValue(key);
        if (v.ValueType() != JsonValueType::String) return std::nullopt;
        if (const auto c = ParseHexColor(v.GetString())) *color = *c;   // other text: the default
    }
    if (o.HasKey(L"startWallpaper")) {
        const IJsonValue v = o.GetNamedValue(L"startWallpaper");
        if (v.ValueType() != JsonValueType::Boolean) return std::nullopt;
        s.startWallpaper = v.GetBoolean();
    }
    if (o.HasKey(L"startScale")) {
        const IJsonValue v = o.GetNamedValue(L"startScale");
        if (v.ValueType() != JsonValueType::Number) return std::nullopt;
        const double scale = v.GetNumber();
        if (scale >= 1 && scale <= 1.4) s.startScale = float(scale);   // 1-1.4, what the tray offers
    }
    if (o.HasKey(L"tilesOpenNewWindow")) {
        const IJsonValue v = o.GetNamedValue(L"tilesOpenNewWindow");
        if (v.ValueType() != JsonValueType::Boolean) return std::nullopt;
        s.tilesOpenNewWindow = v.GetBoolean();
    }
    return s;
}

std::filesystem::path SettingsPath() { return DataDir() / L"settings.json"; }

LoadedSettings LoadSettings(const std::filesystem::path& file) {
    const auto text = ReadWholeFile(file);
    if (!text) {
        std::error_code ec;
        if (!std::filesystem::exists(file, ec)) return {};   // first run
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
