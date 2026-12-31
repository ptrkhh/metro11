#include "check.h"
#include "denied.h"
#include "files.h"
#include "settings.h"
#include <windows.h>

int main() {
    // round trips
    CHECK(SettingsFromJson(SettingsToJson(Settings{})) == Settings{});
    const Settings custom{false, {L"vlc.exe", L"Ünïcode.exe"}};
    CHECK(SettingsFromJson(SettingsToJson(custom)) == custom);
    // missing keys keep their defaults; unknown keys are ignored
    CHECK(SettingsFromJson("{}") == Settings{});
    CHECK(SettingsFromJson("{\"version\":7,\"future\":[1,2]}") == Settings{});
    // a UTF-8 BOM (Notepad, PowerShell 5.1) is skipped
    CHECK(SettingsFromJson("\xEF\xBB\xBF{}") == Settings{});
    CHECK(SettingsFromJson("\xEF\xBB\xBF{\"mode\":false}") == Settings{false, {}});
    // broken input, or a known key with the wrong type, is rejected
    CHECK(!SettingsFromJson("not json").has_value());
    CHECK(!SettingsFromJson("[]").has_value());
    CHECK(!SettingsFromJson("{\"mode\":\"yes\"}").has_value());
    CHECK(!SettingsFromJson("{\"maximizeExclusions\":\"vlc.exe\"}").has_value());
    // exclusions that aren't strings are skipped
    CHECK(SettingsFromJson("{\"maximizeExclusions\":[1,\"a.exe\"]}")->maximizeExclusions ==
          std::vector<std::wstring>{L"a.exe"});
    // the side edges' width: kept when 1-16 DIP; other numbers give the default; not a number: broken
    CHECK(Settings{}.sideStripDip == 4.0f);
    CHECK(SettingsFromJson("{\"sideStripDip\":5}")->sideStripDip == 5.0f);
    CHECK(SettingsFromJson("{\"sideStripDip\":99}")->sideStripDip == 4.0f);
    CHECK(SettingsFromJson("{\"sideStripDip\":0.5}")->sideStripDip == 4.0f);
    CHECK(!SettingsFromJson("{\"sideStripDip\":\"wide\"}").has_value());
    // its old name, from when it was the right edge's: only until the new one is there
    CHECK(SettingsFromJson("{\"rightStripDip\":6}")->sideStripDip == 6.0f);
    CHECK(SettingsFromJson("{\"rightStripDip\":6,\"sideStripDip\":2}")->sideStripDip == 2.0f);
    CHECK(SettingsToJson(Settings{}).find("rightStripDip") == std::string::npos);
    // the corners' size: the same, 1-64 DIP
    CHECK(Settings{}.cornerDip == 24.0f);
    CHECK(SettingsFromJson("{\"cornerDip\":48}")->cornerDip == 48.0f);
    CHECK(SettingsFromJson("{\"cornerDip\":0}")->cornerDip == 24.0f);
    CHECK(SettingsFromJson("{\"cornerDip\":65}")->cornerDip == 24.0f);
    CHECK(!SettingsFromJson("{\"cornerDip\":true}").has_value());
    Settings narrow;
    narrow.sideStripDip = 3;
    narrow.cornerDip = 12;
    CHECK(SettingsFromJson(SettingsToJson(narrow)) == narrow);
    // the charms' size: kept when 1-1.4; other numbers give 1; not a number: broken
    CHECK(Settings{}.charmsScale == 1.0f);
    CHECK(SettingsFromJson("{\"charmsScale\":1.2}")->charmsScale == 1.2f);
    CHECK(SettingsFromJson("{\"charmsScale\":3}")->charmsScale == 1.0f);
    CHECK(SettingsFromJson("{\"charmsScale\":1.5}")->charmsScale == 1.0f);
    CHECK(!SettingsFromJson("{\"charmsScale\":\"big\"}").has_value());
    Settings big;
    big.charmsScale = 1.4f;
    CHECK(SettingsFromJson(SettingsToJson(big)) == big);
    const std::string bigJson = SettingsToJson(big);   // written as 1.4, not as the float widened to a double
    CHECK(bigJson.find("\"charmsScale\":1.4,") != std::string::npos || bigJson.find("\"charmsScale\":1.4}") != std::string::npos);

    const auto dir = std::filesystem::temp_directory_path() / L"metro11-settings-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / L"settings.json";
    const LoadedSettings first = LoadSettings(file);   // first run
    CHECK(!first.existed && first.settings == Settings{});
    CHECK(!first.unreadable);
    CHECK(!first.Parsed());
    CHECK(SaveSettings(file, custom));
    const LoadedSettings again = LoadSettings(file);
    CHECK(again.existed && again.settings == custom);
    CHECK(!again.unreadable);
    CHECK(again.Parsed() && !again.broken);
    CHECK(WriteFileAtomic(file, "{broken"));   // a broken file is set aside
    const LoadedSettings broken = LoadSettings(file);
    CHECK(broken.existed && broken.settings == Settings{});
    CHECK(!broken.unreadable);
    CHECK(broken.broken && !broken.Parsed());
    CHECK(std::filesystem::exists(dir / L"settings.json.bad"));
    // a file that exists but can't be opened is not a first run, and is left alone
    CHECK(SaveSettings(file, custom));
    HANDLE lock = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(lock != INVALID_HANDLE_VALUE);
    const LoadedSettings locked = LoadSettings(file);
    CHECK(locked.existed && locked.unreadable && locked.settings == Settings{});
    CHECK(!locked.Parsed());
    CloseHandle(lock);
    CHECK(LoadSettings(file).settings == custom);
    // broken, and held so that it can't be set aside: the only copy, so it isn't to be saved over
    CHECK(WriteFileAtomic(file, "{broken"));
    lock = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(lock != INVALID_HANDLE_VALUE);
    const LoadedSettings stuck = LoadSettings(file);
    CloseHandle(lock);
    CHECK(stuck.existed && stuck.broken && stuck.unreadable && stuck.settings == Settings{});
    CHECK(ReadWholeFile(file) == "{broken");
    // not even whether it is there can be told: that is no first run either
    CHECK(SaveSettings(file, custom));
    const LoadedSettings denied = WhileDenied(file, [&] { return LoadSettings(file); });
    CHECK(denied.existed && denied.unreadable && !denied.Parsed());
    CHECK(LoadSettings(file).settings == custom);
    CHECK(SettingsPath() == DataDir() / L"settings.json");
    // Personalize [U] and Start size [U]: colours as "#RRGGBB"; a bad colour gives the default; a wrong type is broken
    CHECK(Settings{}.startBackground == 0xFF180052u);
    CHECK(Settings{}.startAccent == 0xFF4617B4u);
    CHECK(!Settings{}.startWallpaper);
    CHECK(Settings{}.startScale == 1.0f);
    Settings look;
    look.startBackground = 0xFF008D8Fu;
    look.startAccent = 0xFF00D1D2u;
    look.startWallpaper = true;
    look.startScale = 1.2f;
    look.appsByDate = true;
    CHECK(SettingsFromJson(SettingsToJson(look)) == look);
    CHECK(SettingsToJson(look).find("\"startBackground\":\"#008D8F\"") != std::string::npos);
    CHECK(SettingsFromJson("{\"startBackground\":\"purple\"}")->startBackground == 0xFF180052u);
    CHECK(!SettingsFromJson("{\"startBackground\":4617}").has_value());
    CHECK(!SettingsFromJson("{\"startWallpaper\":\"yes\"}").has_value());
    CHECK(!SettingsFromJson("{\"appsByDate\":\"yes\"}").has_value());
    CHECK(SettingsFromJson("{\"startScale\":1.5}")->startScale == 1.0f);
    CHECK(!SettingsFromJson("{\"startScale\":\"big\"}").has_value());
    // Start alone can be smaller than Windows' scale, too [U]: 80%
    look.startScale = 0.8f;
    CHECK(SettingsToJson(look).find("\"startScale\":0.8") != std::string::npos && SettingsFromJson(SettingsToJson(look)) == look);
    CHECK(SettingsFromJson("{\"startScale\":0.7}")->startScale == 1.0f);
    CHECK(SettingsFromJson("{\"charmsScale\":0.8}")->charmsScale == 1.0f);
    // the switcher's size [U]: saved and read; missing or out of range: 1; not a number: broken
    CHECK(Settings{}.switcherScale == 1.0f);
    Settings strip;
    strip.switcherScale = 1.4f;
    CHECK(SettingsToJson(strip).find("\"switcherScale\":1.4") != std::string::npos);
    CHECK(SettingsFromJson(SettingsToJson(strip)) == strip);
    CHECK(SettingsFromJson("{\"switcherScale\":1.2}")->switcherScale == 1.2f);
    CHECK(SettingsFromJson("{\"charmsScale\":1.2,\"startScale\":1.4}")->switcherScale == 1.0f);
    CHECK(SettingsFromJson("{\"switcherScale\":1.5}")->switcherScale == 1.0f);
    CHECK(SettingsFromJson("{\"switcherScale\":0.9}")->switcherScale == 1.0f);
    CHECK(!SettingsFromJson("{\"switcherScale\":\"big\"}").has_value());
    // the hidden taskbar [U]: off at first; saved and read; missing: off; of the wrong type: broken
    CHECK(!Settings{}.hideTaskbar);
    Settings hidden;
    hidden.hideTaskbar = true;
    CHECK(SettingsToJson(hidden).find("\"hideTaskbar\":true") != std::string::npos);
    CHECK(SettingsFromJson(SettingsToJson(hidden)) == hidden);
    CHECK(SettingsFromJson("{\"hideTaskbar\":true}") == hidden);
    CHECK(SettingsFromJson("{\"mode\":true}")->hideTaskbar == false);
    CHECK(!SettingsFromJson("{\"hideTaskbar\":\"yes\"}").has_value());
    CHECK(!SettingsFromJson("{\"hideTaskbar\":1}").has_value());
    // the clock box's numbers [U]; "batteryPercent" is what an old file calls them, and counts if there is no "clockNumbers" yet
    CHECK(!Settings{}.clockNumbers && SettingsFromJson("{\"clockNumbers\":true}")->clockNumbers);
    CHECK(!SettingsFromJson("{\"clockNumbers\":1}").has_value());
    const auto old = SettingsFromJson("{\"batteryPercent\":true}");
    CHECK(old && old->clockNumbers);
    CHECK(SettingsToJson(*old).find("\"clockNumbers\":true") != std::string::npos && SettingsToJson(*old).find("batteryPercent") == std::string::npos);
    CHECK(!SettingsFromJson("{\"batteryPercent\":true,\"clockNumbers\":false}")->clockNumbers);
    // "Clear notifications when opening a tile" [U]: off at first; saved and read; missing: off; of the wrong type: broken
    CHECK(!Settings{}.clearNotesOnOpen && !SettingsFromJson("{\"mode\":true}")->clearNotesOnOpen);
    Settings clears;
    clears.clearNotesOnOpen = true;
    CHECK(SettingsToJson(clears).find("\"clearNotesOnOpen\":true") != std::string::npos && SettingsFromJson(SettingsToJson(clears)) == clears);
    CHECK(!SettingsFromJson("{\"clearNotesOnOpen\":1}").has_value());
    // the old tray toggle's key (now each tile's own "newWindow") is ignored, whatever its value
    CHECK(SettingsFromJson("{\"tilesOpenNewWindow\":true}") == Settings{});
    CHECK(SettingsFromJson("{\"tilesOpenNewWindow\":\"yes\"}") == Settings{});
    // nested deeper than Windows' parser goes, where it throws: broken, like any other
    const std::string deep = std::string(100000, '[') + std::string(100000, ']');
    CHECK(!SettingsFromJson(deep) && !SettingsFromJson("{\"future\":" + deep + "}"));
    std::filesystem::remove_all(dir);
}
