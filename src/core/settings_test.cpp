#include "check.h"
#include "files.h"
#include "settings.h"

int main() {
    // round trips
    CHECK(SettingsFromJson(SettingsToJson(Settings{})) == Settings{});
    const Settings custom{false, {L"vlc.exe", L"Ünïcode.exe"}};
    CHECK(SettingsFromJson(SettingsToJson(custom)) == custom);
    // missing keys keep their defaults; unknown keys are ignored
    CHECK(SettingsFromJson("{}") == Settings{});
    CHECK(SettingsFromJson("{\"version\":7,\"future\":[1,2]}") == Settings{});
    // broken input, or a known key with the wrong type, is rejected
    CHECK(!SettingsFromJson("not json").has_value());
    CHECK(!SettingsFromJson("[]").has_value());
    CHECK(!SettingsFromJson("{\"mode\":\"yes\"}").has_value());
    CHECK(!SettingsFromJson("{\"maximizeExclusions\":\"vlc.exe\"}").has_value());
    // exclusions that aren't strings are skipped
    CHECK(SettingsFromJson("{\"maximizeExclusions\":[1,\"a.exe\"]}")->maximizeExclusions ==
          std::vector<std::wstring>{L"a.exe"});

    const auto dir = std::filesystem::temp_directory_path() / L"metro11-settings-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / L"settings.json";
    const LoadedSettings first = LoadSettings(file);   // first run
    CHECK(!first.existed && first.settings == Settings{});
    CHECK(SaveSettings(file, custom));
    const LoadedSettings again = LoadSettings(file);
    CHECK(again.existed && again.settings == custom);
    CHECK(WriteFileAtomic(file, "{broken"));   // a broken file is set aside
    const LoadedSettings broken = LoadSettings(file);
    CHECK(broken.existed && broken.settings == Settings{});
    CHECK(std::filesystem::exists(dir / L"settings.json.bad"));
    CHECK(SettingsPath() == DataDir() / L"settings.json");
    std::filesystem::remove_all(dir);
}
