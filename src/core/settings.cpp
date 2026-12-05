#include "settings.h"
#include <windows.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include "files.h"

using namespace winrt::Windows::Data::Json;

std::string SettingsToJson(const Settings& s) {
    JsonObject o;
    o.SetNamedValue(L"version", JsonValue::CreateNumberValue(1));
    o.SetNamedValue(L"mode", JsonValue::CreateBooleanValue(s.mode));
    JsonArray exclusions;
    for (const auto& e : s.maximizeExclusions) exclusions.Append(JsonValue::CreateStringValue(e));
    o.SetNamedValue(L"maximizeExclusions", exclusions);
    return winrt::to_string(o.Stringify());
}

std::optional<Settings> SettingsFromJson(const std::string& json) {
    JsonObject o{nullptr};
    if (!JsonObject::TryParse(winrt::to_hstring(json), o)) return std::nullopt;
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
    return s;
}

std::filesystem::path SettingsPath() { return DataDir() / L"settings.json"; }

LoadedSettings LoadSettings(const std::filesystem::path& file) {
    const auto text = ReadWholeFile(file);
    if (!text) return {};
    if (const auto s = SettingsFromJson(*text)) return {*s, true};
    Log("settings: %ls is broken; set aside as .bad, using defaults", file.c_str());
    std::filesystem::path bad = file;
    bad += L".bad";
    MoveFileExW(file.c_str(), bad.c_str(), MOVEFILE_REPLACE_EXISTING);
    return {Settings{}, true};
}

bool SaveSettings(const std::filesystem::path& file, const Settings& s) {
    return WriteFileAtomic(file, SettingsToJson(s));
}
