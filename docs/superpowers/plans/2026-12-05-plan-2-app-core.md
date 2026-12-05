# metro11 Plan 2: App Core

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Ship `metro11.exe` as a tray app that:
- Turns Windows 8 mode on and off: taskbar auto-hide, Windows' own edge swipes, and forced maximize.
- Always puts Windows' own settings back.
- Restarts itself after a crash or hang.
- Starts at sign-in.
- Is built and tested by CI for ARM64 and x64.

**Architecture:** One exe with two roles.
- Started plainly, `metro11.exe` is the watchdog. It starts itself again with `--app` and restarts that process after a crash or a hang.
- The app owns a hidden window, the tray icon, the mode (with a backup of Windows' own values), and forced maximize through WinEvent hooks.
- Code that can be tested without touching Windows' settings lives in the static library `metro11_core`, with CTest tests beside it.
- The thin wrappers around system calls are checked on the device.

**Tech Stack:** C++20, MSVC, the CMake presets and `scripts/build.ps1` from Plan 1, CTest with `tests/check.h`, Win32 (`Shell_NotifyIcon`, `SHAppBarMessage`, `SystemParametersInfo`, `SetWinEventHook`), `Windows.Data.Json` through C++/WinRT, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-05-metro11-design.md`, sections 8, 9.1, 9.2, 9.8, 11 and 14. Plan 1's findings: `docs/prototypes/edge-spike-findings.md`.

**Where this runs:** on the user's ARM64 2-in-1, with Claude Code running there. Steps that say "Ask the user" need the user. Running the app turns Windows 8 mode on on that machine; every device step ends with Windows' own settings back.

## Global Constraints

- Windows 11 24H2 and newer; ARM64 and x64 builds.
- Runs as a normal user, never elevated. No `uiAccess`, nothing injected into other processes, no network.
- One instance. Per-monitor DPI aware (v2).
- Failure even if it works: "Leaving Windows changed after exit, a crash loop, or removal: taskbar stuck on auto-hide, edge swipes stuck off."
- "Before changing a Windows setting (taskbar auto-hide; left- and right-edge swipes), record its original value. Exiting the mode restores it."
- "Use Windows' own auto-hide (`SHAppBarMessage` with `ABM_SETSTATE`)." We never touch the bottom edge. "Don't use the `AllowEdgeSwipe` policy."
- Windows' edge swipes: the undocumented `SystemParametersInfo` actions 0x92/0x93, left edge index 14, right edge index 15, with the layout guard. "If the check fails, leave Windows' swipes alone and tell the user."
- "Settings and the Start layout are JSON files in `%LOCALAPPDATA%\metro11`."
- "First run registers autostart (HKCU Run key)".
- "Tray menu [C]: Enter or Exit Windows 8 mode, and Quit. Quit exits the mode first."
- "After 3 crashes within 5 minutes, the watchdog restores stock Windows settings, turns the mode off so the next start begins with only the tray icon [U], stops, and shows a notice."
- "Sign-out and shutdown leave the mode's settings in place; the next sign-in finds them already applied [U]."
- Quit "means 'stop for now': the next start enters the mode again if it was on [U]."
- Forced maximize, from section 9.8:
  - "Only resizable main windows get maximized: top-level, visible, unowned, not a tool window, resizable with a maximize box, not cloaked, not ours, not shell UI."
  - "Windows snapped by Windows 11 (halves, thirds, quarters, snap layouts) are left alone."
  - "Apply the rule when a window appears, when it is restored, and when a move or resize ends without a snap."
  - "Never fight an app: give up on a window after a few failed attempts."
  - "The settings file holds an exclusion list of apps. No UI for it in v1."
  - "Maximize on the monitor the window is on."
- Not in this plan: charms, Start, the switcher and edge strips (Plans 3–5); the admin helper, packaging and Uninstall (Plan 6). While the mode is on, a right-edge swipe does nothing until Plan 3 adds charms. That is expected.

## Review Focus

1. **Every path that changes Windows' settings has a path that restores them:** Exit mode, Quit, a crash loop (the watchdog), and the next start with the mode off, which cleans up a leftover backup. Tests in Task 3; device checks in Tasks 5, 6 and 10.
2. **A second start, or a restart after a crash, must not overwrite the backup with the mode's own values.** Test in Task 3.
3. **The watchdog must not restart the app during sign-out or shutdown, and it must stop after a crash loop.** Task 6.
4. **Forced maximize must leave snapped, full-screen, minimized, fixed-size and dialog windows alone, and give up on a window that keeps undoing it.** Tests in Task 7; device checks in Task 8.
5. **Our threads never wait on another app.** We use `ShowWindowAsync`, and `SendMessageTimeout` with `SMTO_ABORTIFHUNG` in the watchdog.

## File Structure

```
src/CMakeLists.txt              add_subdirectory(core) and (app)
src/core/                       static library metro11_core; *_test.cpp files are CTest tests
  CMakeLists.txt
  files.h/.cpp                  data folder, exe path, atomic file writes, the log
  settings.h/.cpp               settings.json (mode, maximize exclusions) via Windows.Data.Json
  stock.h/.cpp                  Windows' own values and their backup text format
  mode.h/.cpp                   EnterMode / ExitMode over a WindowsSettings seam
  system.cpp                    the real WindowsSettings: auto-hide, edge swipes (0x92/0x93 + guard)
  system_check.cpp              manual device tool: prints the live values, --flip tests the wrappers
  crash_loop.h/.cpp             "3 crashes within 5 minutes"
  window_rules.h/.cpp           which windows forced maximize manages; FightGuard
src/app/                        metro11.exe (WIN32 subsystem)
  CMakeLists.txt
  main.cpp                      role switch: watchdog, or --app
  app.h/.cpp                    hidden window, tray menu, mode on/off, autostart, Explorer restarts
  tray.h/.cpp                   tray icon (a 2x2 tile glyph drawn at runtime) and notifications
  watchdog.h/.cpp               start, supervise and restart the app
  maximizer.h/.cpp              WinEvent hooks that apply window_rules
.github/workflows/build.yml     CI: ARM64 and x64, Release, with tests
docs/checklists/robustness.md   the device checklist from spec section 14
```

Data files, all in `%LOCALAPPDATA%\metro11`:
- `settings.json`: `{"version":1,"mode":true,"maximizeExclusions":[]}`
- `stock-backup.txt`: exists only while the mode has changed Windows.
- `metro11.log`

---

### Task 1: Core library: files and log

**Files:**
- Create: `src/CMakeLists.txt`, `src/core/CMakeLists.txt`, `src/core/files.h`, `src/core/files.cpp`, `src/core/files_test.cpp`
- Modify: `CMakeLists.txt` (append `add_subdirectory(src)`)

**Interfaces:**
- Consumes: `CHECK` from `tests/check.h` (Plan 1).
- Produces: `files.h`, below.
  - The CMake function `metro11_test(<name>)` builds `<name>.cpp` beside the code, links it to `metro11_core` and registers it with CTest.
  - Later tasks add sources with `target_sources(metro11_core PRIVATE <file>.cpp)`.

```cpp
std::filesystem::path DataDir();                                              // %LOCALAPPDATA%\metro11, created
std::wstring ExePath();                                                       // the running exe
std::optional<std::string> ReadWholeFile(const std::filesystem::path& file);  // nullopt if unreadable
bool WriteFileAtomic(const std::filesystem::path& file, std::string_view bytes);
void Log(const char* format, ...);                                            // printf-style, one line
void RotateLog();                                                             // at startup
```

- [ ] **Step 1: Write the failing test `src/core/files_test.cpp`**

```cpp
#include "check.h"
#include "files.h"

int main() {
    const auto dir = std::filesystem::temp_directory_path() / L"metro11-files-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / L"a.txt";

    CHECK(!ReadWholeFile(file).has_value());
    CHECK(WriteFileAtomic(file, "one\n"));
    CHECK(ReadWholeFile(file) == "one\n");
    CHECK(WriteFileAtomic(file, "two"));   // replaces the old content
    CHECK(ReadWholeFile(file) == "two");
    CHECK(!std::filesystem::exists(dir / L"a.txt.tmp"));
    CHECK(!WriteFileAtomic(dir / L"no-such-dir" / L"b.txt", "x"));

    CHECK(DataDir().filename() == L"metro11");
    CHECK(std::filesystem::is_directory(DataDir()));
    CHECK(ExePath().ends_with(L"files_test.exe"));
    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Add the header, an empty `files.cpp` and the CMake files, then run the test to see it fail**

`src/core/files.h`:

```cpp
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// %LOCALAPPDATA%\metro11, created if missing.
std::filesystem::path DataDir();
// Full path of the running exe.
std::wstring ExePath();
// The whole file; nullopt if it can't be read.
std::optional<std::string> ReadWholeFile(const std::filesystem::path& file);
// Writes and flushes <file>.tmp, then renames it over `file`, so readers never see half a file.
// False if anything fails; the parent folder must exist.
bool WriteFileAtomic(const std::filesystem::path& file, std::string_view bytes);
// Appends a timestamped line to DataDir()\metro11.log. Safe from any thread and from both metro11 processes.
void Log(const char* format, ...);
// At startup: a log over 1 MB is renamed to metro11.log.old.
void RotateLog();
```

`src/CMakeLists.txt`:

```cmake
add_subdirectory(core)
```

`src/core/CMakeLists.txt`:

```cmake
add_library(metro11_core STATIC files.cpp)
target_include_directories(metro11_core PUBLIC .)

# A unit test: <name>.cpp beside the code, linked to metro11_core, run by CTest.
function(metro11_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE metro11_core)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

metro11_test(files_test)
```

Append `add_subdirectory(src)` to the root `CMakeLists.txt`. Create `src/core/files.cpp` empty.

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved externals for the `files.h` functions.

- [ ] **Step 3: Implement `src/core/files.cpp`**

```cpp
#include "files.h"
#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <sstream>

std::filesystem::path DataDir() {
    wchar_t buffer[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, MAX_PATH);
    const std::filesystem::path base =
        n > 0 && n < MAX_PATH ? std::filesystem::path(buffer) : std::filesystem::temp_directory_path();
    std::error_code ignored;
    std::filesystem::create_directories(base / L"metro11", ignored);
    return base / L"metro11";
}

std::wstring ExePath() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
        if (n < path.size()) {
            path.resize(n);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

std::optional<std::string> ReadWholeFile(const std::filesystem::path& file) {
    std::ifstream f(file, std::ios::binary);
    if (!f) return std::nullopt;
    std::ostringstream text;
    text << f.rdbuf();
    return text.str();
}

bool WriteFileAtomic(const std::filesystem::path& file, std::string_view bytes) {
    std::filesystem::path temp = file;
    temp += L".tmp";
    const HANDLE h = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(h, bytes.data(), DWORD(bytes.size()), &written, nullptr) && written == bytes.size() &&
                    FlushFileBuffers(h);
    CloseHandle(h);
    if (ok && MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(temp.c_str());
    return false;
}

static const std::filesystem::path& LogPath() {
    static const std::filesystem::path path = DataDir() / L"metro11.log";
    return path;
}

void Log(const char* format, ...) {
    char text[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char line[1200];
    const int n = snprintf(line, sizeof line, "%04d-%02d-%02d %02d:%02d:%02d.%03d %5lu %s\r\n", t.wYear, t.wMonth,
                           t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentProcessId(), text);
    OutputDebugStringA(line);
    const HANDLE h = CreateFileW(LogPath().c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, line, DWORD(std::clamp(n, 0, int(sizeof line) - 1)), &written, nullptr);
    CloseHandle(h);
}

void RotateLog() {
    std::error_code ec;
    if (std::filesystem::file_size(LogPath(), ec) <= 1024 * 1024 || ec) return;
    std::filesystem::path old = LogPath();
    old += L".old";
    MoveFileExW(LogPath().c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING);
}
```

- [ ] **Step 4: Run the tests to see them pass**

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 6` (Plan 1's 5, plus `files_test`).

- [ ] **Step 5: Commit**

```bash
git add CMakeLists.txt src
git commit -m "core: add data folder, atomic file writes and log"
```

### Task 2: Settings file

**Files:**
- Create: `src/core/settings.h`, `src/core/settings.cpp`, `src/core/settings_test.cpp`
- Modify: `src/core/CMakeLists.txt`

**Interfaces:**
- Consumes: `ReadWholeFile`, `WriteFileAtomic`, `DataDir`, `Log` (Task 1).
- Produces: `settings.h`, below. It links `windowsapp` publicly. C++/WinRT initializes the apartment it needs by itself, so callers do nothing special.

```cpp
struct Settings { bool mode = true; std::vector<std::wstring> maximizeExclusions; };   // with operator==
std::string SettingsToJson(const Settings& s);
std::optional<Settings> SettingsFromJson(const std::string& json);
std::filesystem::path SettingsPath();                                           // DataDir()\settings.json
struct LoadedSettings { Settings settings; bool existed = false; };
LoadedSettings LoadSettings(const std::filesystem::path& file);
bool SaveSettings(const std::filesystem::path& file, const Settings& s);
```

- [ ] **Step 1: Write the failing test `src/core/settings_test.cpp`**

```cpp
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
```

- [ ] **Step 2: Add the header, an empty `settings.cpp` and the test target, then run the test to see it fail**

`src/core/settings.h`:

```cpp
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

struct Settings {
    bool mode = true;                               // Windows 8 mode on
    std::vector<std::wstring> maximizeExclusions;   // exe names forced maximize leaves alone, e.g. L"vlc.exe"
    bool operator==(const Settings&) const = default;
};

// settings.json: {"version":1,"mode":true,"maximizeExclusions":["vlc.exe"]}
std::string SettingsToJson(const Settings& s);
// nullopt if the text isn't a JSON object, or a known key has the wrong type. Missing keys keep their defaults.
std::optional<Settings> SettingsFromJson(const std::string& json);

std::filesystem::path SettingsPath();   // DataDir()\settings.json

struct LoadedSettings {
    Settings settings;
    bool existed = false;   // false on the first run
};
// A missing file gives defaults with existed = false. A broken one is renamed to <file>.bad and gives defaults.
LoadedSettings LoadSettings(const std::filesystem::path& file);
bool SaveSettings(const std::filesystem::path& file, const Settings& s);
```

Append to `src/core/CMakeLists.txt`:

```cmake
target_sources(metro11_core PRIVATE settings.cpp)
target_link_libraries(metro11_core PUBLIC windowsapp)
metro11_test(settings_test)
```

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved externals for the `settings.h` functions.

- [ ] **Step 3: Implement `src/core/settings.cpp`**

```cpp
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
```

- [ ] **Step 4: Run the tests to see them pass**

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 7`

- [ ] **Step 5: Commit**

```bash
git add src/core
git commit -m "core: add settings.json with mode and maximize exclusions"
```

### Task 3: Stock values, backup and mode switching

**Files:**
- Create: `src/core/stock.h`, `src/core/stock.cpp`, `src/core/stock_test.cpp`, `src/core/mode.h`, `src/core/mode.cpp`, `src/core/mode_test.cpp`
- Modify: `src/core/CMakeLists.txt`

**Interfaces:**
- Consumes: `ReadWholeFile`, `WriteFileAtomic`, `DataDir`, `Log` (Task 1).
- Produces: `stock.h` and `mode.h`, below.
  - `RealWindowsSettings()` is declared here and defined in Task 4.
  - Tests build their own `WindowsSettings` from lambdas.

```cpp
struct EdgeSwipes { bool left = true, right = true; };                       // with operator==
struct Stock { bool taskbarAutoHide = false; std::optional<EdgeSwipes> edgeSwipes; };   // with operator==
std::string FormatStock(const Stock& s);
std::optional<Stock> ParseStock(std::string_view text);

struct WindowsSettings {
    std::function<bool()> readTaskbarAutoHide;
    std::function<bool(bool)> writeTaskbarAutoHide;
    std::function<std::optional<EdgeSwipes>()> readEdgeSwipes;
    std::function<bool(EdgeSwipes)> writeEdgeSwipes;   // live
    std::function<void(EdgeSwipes)> saveEdgeSwipes;    // registry only, for the next sign-in
};
WindowsSettings RealWindowsSettings();
std::filesystem::path BackupPath();                    // DataDir()\stock-backup.txt
struct EnterResult { bool ok = false; bool edgeSwipesOff = false; };
EnterResult EnterMode(const WindowsSettings& w, const std::filesystem::path& backup);
bool ExitMode(const WindowsSettings& w, const std::filesystem::path& backup);
```

- [ ] **Step 1: Write the failing tests**

`src/core/stock_test.cpp`:

```cpp
#include "check.h"
#include "stock.h"

int main() {
    const Stock full{true, EdgeSwipes{true, false}};
    CHECK(FormatStock(full) == "autohide=1\nleft=1\nright=0\n");
    CHECK(ParseStock(FormatStock(full)) == full);
    const Stock noSwipes{false, std::nullopt};
    CHECK(FormatStock(noSwipes) == "autohide=0\n");
    CHECK(ParseStock(FormatStock(noSwipes)) == noSwipes);
    CHECK(ParseStock("autohide=1\r\nleft=0\r\nright=0\r\n") == Stock{true, EdgeSwipes{false, false}});
    CHECK(ParseStock("autohide=0\nfuture=whatever\n") == noSwipes);   // keys from a newer version are ignored
    CHECK(!ParseStock("").has_value());
    CHECK(!ParseStock("left=1\nright=1\n").has_value());      // no autohide
    CHECK(!ParseStock("autohide=1\nleft=1\n").has_value());   // left without right
    CHECK(!ParseStock("autohide=2\n").has_value());
    CHECK(!ParseStock("garbage").has_value());
}
```

`src/core/mode_test.cpp`. A fake Windows records what the mode does. `[Review Focus 1, 2]`

```cpp
#include "check.h"
#include "files.h"
#include "mode.h"

struct FakeWindows {
    bool autoHide = false;
    std::optional<EdgeSwipes> swipes = EdgeSwipes{true, true};   // nullopt: unreadable
    bool swipesWritable = true;                                  // false: the live switch refuses
    std::optional<EdgeSwipes> saved;                             // the last registry-only save

    WindowsSettings Api() {
        return {
            [this] { return autoHide; },
            [this](bool on) { autoHide = on; return true; },
            [this] { return swipes; },
            [this](EdgeSwipes s) {
                if (!swipesWritable || !swipes) return false;
                swipes = s;
                return true;
            },
            [this](EdgeSwipes s) { saved = s; },
        };
    }
};

int main() {
    const auto dir = std::filesystem::temp_directory_path() / L"metro11-mode-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto backup = dir / L"stock-backup.txt";
    const Stock original{false, EdgeSwipes{true, true}};

    {   // enter, then exit: the originals come back and the backup goes
        FakeWindows win;
        const EnterResult r = EnterMode(win.Api(), backup);
        CHECK(r.ok && r.edgeSwipesOff);
        CHECK(win.autoHide && win.swipes == EdgeSwipes{false, false});
        CHECK(ParseStock(*ReadWholeFile(backup)) == original);
        CHECK(ExitMode(win.Api(), backup));
        CHECK(!win.autoHide && win.swipes == EdgeSwipes{true, true});
        CHECK(!std::filesystem::exists(backup));
    }
    {   // entering again (a second start, or a restart after a crash) keeps the first backup
        FakeWindows win;
        EnterMode(win.Api(), backup);
        EnterMode(win.Api(), backup);   // Windows now holds the mode's values
        CHECK(ParseStock(*ReadWholeFile(backup)) == original);
        CHECK(ExitMode(win.Api(), backup));
        CHECK(!win.autoHide && win.swipes == EdgeSwipes{true, true});
    }
    {   // edge swipes that can't be read are left alone
        FakeWindows win;
        win.swipes = std::nullopt;
        const EnterResult r = EnterMode(win.Api(), backup);
        CHECK(r.ok && !r.edgeSwipesOff && win.autoHide);
        CHECK(ParseStock(*ReadWholeFile(backup)) == Stock{false, std::nullopt});
        CHECK(ExitMode(win.Api(), backup));
        CHECK(!win.autoHide);
    }
    {   // the live switch refuses (unknown layout): the swipes stay on; exit saves them for the next
        // sign-in and keeps the backup for another try
        FakeWindows win;
        win.swipesWritable = false;
        const EnterResult r = EnterMode(win.Api(), backup);
        CHECK(r.ok && !r.edgeSwipesOff && win.swipes == EdgeSwipes{true, true});
        CHECK(!ExitMode(win.Api(), backup));
        CHECK(win.saved == EdgeSwipes{true, true} && !win.autoHide);
        CHECK(std::filesystem::exists(backup));
        std::filesystem::remove(backup);
    }
    {   // exit without a backup changes nothing
        FakeWindows win;
        win.autoHide = true;
        CHECK(!ExitMode(win.Api(), backup));
        CHECK(win.autoHide);
    }
    {   // a broken backup counts as Windows' defaults
        FakeWindows win;
        win.autoHide = true;
        CHECK(WriteFileAtomic(backup, "garbage"));
        CHECK(EnterMode(win.Api(), backup).ok);
        CHECK(ParseStock(*ReadWholeFile(backup)) == original);
        std::filesystem::remove(backup);
    }
    {   // no backup can be written: nothing changes
        FakeWindows win;
        CHECK(!EnterMode(win.Api(), dir / L"no-such-dir" / L"b.txt").ok);
        CHECK(!win.autoHide && win.swipes == EdgeSwipes{true, true});
    }
    CHECK(BackupPath() == DataDir() / L"stock-backup.txt");
    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Add the headers, empty `stock.cpp` and `mode.cpp`, and the test targets, then run the tests to see them fail**

`src/core/stock.h`:

```cpp
#pragma once
#include <optional>
#include <string>
#include <string_view>

struct EdgeSwipes {   // Windows' own left and right edge swipes switched on?
    bool left = true, right = true;
    bool operator==(const EdgeSwipes&) const = default;
};

// Windows' own values for what the mode changes, saved before the mode changes them.
struct Stock {
    bool taskbarAutoHide = false;
    std::optional<EdgeSwipes> edgeSwipes;   // nullopt: unreadable, so the mode leaves them alone
    bool operator==(const Stock&) const = default;
};

// "autohide=0\nleft=1\nright=1\n"; left and right are left out when edgeSwipes is nullopt.
std::string FormatStock(const Stock& s);
// nullopt unless autohide is there and left and right are both there or both absent. Other keys are ignored.
std::optional<Stock> ParseStock(std::string_view text);
```

`src/core/mode.h`:

```cpp
#pragma once
#include <filesystem>
#include <functional>
#include <optional>
#include "stock.h"

// The Windows settings the mode changes. RealWindowsSettings() (system.cpp) uses the real ones; tests pass fakes.
struct WindowsSettings {
    std::function<bool()> readTaskbarAutoHide;
    std::function<bool(bool)> writeTaskbarAutoHide;              // false if not applied
    std::function<std::optional<EdgeSwipes>()> readEdgeSwipes;   // nullopt if unreadable
    std::function<bool(EdgeSwipes)> writeEdgeSwipes;             // live; false if Windows refused or the layout is unknown
    std::function<void(EdgeSwipes)> saveEdgeSwipes;              // registry only: applies at the next sign-in
};
WindowsSettings RealWindowsSettings();

std::filesystem::path BackupPath();   // DataDir()\stock-backup.txt

struct EnterResult {
    bool ok = false;              // false: no backup could be written, so nothing was changed
    bool edgeSwipesOff = false;   // false: Windows' edge swipes were left on
};
// Saves Windows' values to `backup` unless one is already there (it then holds the true originals, for
// example after a crash), then turns taskbar auto-hide on and Windows' edge swipes off.
EnterResult EnterMode(const WindowsSettings& w, const std::filesystem::path& backup);
// Writes the backup's values back and deletes the backup. Edge swipes that can't be restored live are saved
// for the next sign-in. False, with the backup kept, if there is no usable backup or a live write failed.
bool ExitMode(const WindowsSettings& w, const std::filesystem::path& backup);
```

Append to `src/core/CMakeLists.txt`:

```cmake
target_sources(metro11_core PRIVATE stock.cpp mode.cpp)
metro11_test(stock_test)
metro11_test(mode_test)
```

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved externals for the `stock.h` and `mode.h` functions.

- [ ] **Step 3: Implement `src/core/stock.cpp` and `src/core/mode.cpp`**

`src/core/stock.cpp`:

```cpp
#include "stock.h"

std::string FormatStock(const Stock& s) {
    std::string text = s.taskbarAutoHide ? "autohide=1\n" : "autohide=0\n";
    if (s.edgeSwipes) {
        text += s.edgeSwipes->left ? "left=1\n" : "left=0\n";
        text += s.edgeSwipes->right ? "right=1\n" : "right=0\n";
    }
    return text;
}

std::optional<Stock> ParseStock(std::string_view text) {
    std::optional<bool> autoHide, left, right;
    while (!text.empty()) {
        const size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.empty()) continue;
        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) return std::nullopt;
        const std::string_view key = line.substr(0, eq), value = line.substr(eq + 1);
        std::optional<bool>* slot = key == "autohide" ? &autoHide : key == "left" ? &left : key == "right" ? &right : nullptr;
        if (!slot) continue;   // a key from a newer version
        if (value != "0" && value != "1") return std::nullopt;
        *slot = value == "1";
    }
    if (!autoHide || left.has_value() != right.has_value()) return std::nullopt;
    Stock s{*autoHide};
    if (left) s.edgeSwipes = EdgeSwipes{*left, *right};
    return s;
}
```

`src/core/mode.cpp`:

```cpp
#include "mode.h"
#include "files.h"

std::filesystem::path BackupPath() { return DataDir() / L"stock-backup.txt"; }

EnterResult EnterMode(const WindowsSettings& w, const std::filesystem::path& backup) {
    const auto text = ReadWholeFile(backup);
    std::optional<Stock> stock = text ? ParseStock(*text) : std::nullopt;
    if (!stock) {
        // No backup: Windows' current values are the originals. A broken one: Windows' defaults are the best guess.
        if (text) Log("mode: broken backup, assuming Windows' defaults");
        stock = text ? Stock{false, EdgeSwipes{}} : Stock{w.readTaskbarAutoHide(), w.readEdgeSwipes()};
        if (!WriteFileAtomic(backup, FormatStock(*stock))) return {};
    }
    w.writeTaskbarAutoHide(true);
    return {true, stock->edgeSwipes && w.writeEdgeSwipes({false, false})};
}

bool ExitMode(const WindowsSettings& w, const std::filesystem::path& backup) {
    const auto text = ReadWholeFile(backup);
    const std::optional<Stock> stock = text ? ParseStock(*text) : std::nullopt;
    if (!stock) return false;
    bool ok = w.writeTaskbarAutoHide(stock->taskbarAutoHide);
    if (stock->edgeSwipes && !w.writeEdgeSwipes(*stock->edgeSwipes)) {
        w.saveEdgeSwipes(*stock->edgeSwipes);   // at least the next sign-in gets them back
        ok = false;
    }
    if (ok) {
        std::error_code ignored;
        std::filesystem::remove(backup, ignored);
    }
    return ok;
}
```

- [ ] **Step 4: Run the tests to see them pass**

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 9`

- [ ] **Step 5: Commit**

```bash
git add src/core
git commit -m "core: add the stock backup and mode enter/exit"
```

### Task 4: Real Windows settings

**Files:**
- Create: `src/core/system.cpp`, `src/core/system_check.cpp`
- Modify: `src/core/CMakeLists.txt`

**Interfaces:**
- Consumes: `WindowsSettings`, `EdgeSwipes` (Task 3); `Log` (Task 1).
- Produces:
  - `RealWindowsSettings()` (declared in `mode.h`).
  - The manual tool `system_check.exe`. It prints `autohide=<0|1> left=<0|1|?> right=<0|1|?>`. With `--flip` it flips each value and puts it back, prints `ok` or `FAILED` per step, and exits non-zero on any failure. It is not a CTest test, because it changes live settings.

- [ ] **Step 1: Write `src/core/system.cpp`**

This code moves out of `prototypes/edge-spike/edgy.cpp`; the prototype stays until Plan 3 deletes it.

```cpp
#include <windows.h>
#include <shellapi.h>
#include <array>
#include "files.h"
#include "mode.h"

namespace {
// Windows keeps the live touch settings in win32k; HKCU\...\Wisp\Touch is only its saved copy, so writing the
// registry changes nothing until the next sign-in. Settings > Bluetooth & devices > Touch uses these
// undocumented SystemParametersInfo actions (docs/prototypes/edge-spike-findings.md): 17 DWORDs, Windows' edge
// swipes at [14] (left) and [15] (right). With SPIF_UPDATEINIFILE, win32k writes the 17 registry values itself.
constexpr UINT kSpiGetTouchSettings = 0x92, kSpiSetTouchSettings = 0x93;
constexpr size_t kLeftEdge = 14, kRightEdge = 15;
using TouchSettings = std::array<DWORD, 17>;
constexpr wchar_t kWispTouch[] = L"Software\\Microsoft\\Wisp\\Touch";

std::optional<TouchSettings> GetTouchSettings() {
    TouchSettings t{};
    if (!SystemParametersInfoW(kSpiGetTouchSettings, sizeof t, t.data(), 0)) return std::nullopt;
    return t;
}

bool SetTouchSettings(TouchSettings t) {
    return SystemParametersInfoW(kSpiSetTouchSettings, sizeof t, t.data(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != FALSE;
}

std::optional<DWORD> ReadSavedEdge(const wchar_t* name) {
    DWORD v = 0, size = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, kWispTouch, name, RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS)
        return std::nullopt;
    return v;
}

std::optional<EdgeSwipes> ReadEdgeSwipes() {
    const auto t = GetTouchSettings();
    if (!t) return std::nullopt;
    return EdgeSwipes{(*t)[kLeftEdge] != 0, (*t)[kRightEdge] != 0};
}

bool WriteEdgeSwipes(EdgeSwipes s) {
    const auto original = GetTouchSettings();
    if (!original) return false;
    TouchSettings t = *original;
    t[kLeftEdge] = s.left ? 1 : 0;
    t[kRightEdge] = s.right ? 1 : 0;
    if (!SetTouchSettings(t)) return false;
    // A different struct layout on some Windows build would have changed another touch setting. win32k
    // just saved the struct, so the saved edge values show whether we hit the right fields.
    if (ReadSavedEdge(L"Left_Edgy_Enabled") != t[kLeftEdge] || ReadSavedEdge(L"Right_Edgy_Enabled") != t[kRightEdge]) {
        SetTouchSettings(*original);
        Log("edge swipes: unknown touch settings layout, left alone");
        return false;
    }
    return true;
}

void SaveEdgeSwipes(EdgeSwipes s) {
    const DWORD left = s.left ? 1 : 0, right = s.right ? 1 : 0;
    RegSetKeyValueW(HKEY_CURRENT_USER, kWispTouch, L"Left_Edgy_Enabled", REG_DWORD, &left, sizeof left);
    RegSetKeyValueW(HKEY_CURRENT_USER, kWispTouch, L"Right_Edgy_Enabled", REG_DWORD, &right, sizeof right);
}

bool ReadTaskbarAutoHide() {
    APPBARDATA abd{sizeof abd};
    return (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0;
}

bool WriteTaskbarAutoHide(bool on) {
    APPBARDATA abd{sizeof abd};
    abd.hWnd = FindWindowW(L"Shell_TrayWnd", nullptr);
    abd.lParam = on ? ABS_AUTOHIDE : 0;
    SHAppBarMessage(ABM_SETSTATE, &abd);
    return ReadTaskbarAutoHide() == on;
}
}   // namespace

WindowsSettings RealWindowsSettings() {
    return {ReadTaskbarAutoHide, WriteTaskbarAutoHide, ReadEdgeSwipes, WriteEdgeSwipes, SaveEdgeSwipes};
}
```

- [ ] **Step 2: Write `src/core/system_check.cpp`**

```cpp
// Manual device check for system.cpp. With --flip it changes live Windows settings and puts them back,
// so it isn't a CTest test.
#include <cstdio>
#include <string_view>
#include "mode.h"

int wmain(int argc, wchar_t** argv) {
    const WindowsSettings w = RealWindowsSettings();
    const bool autoHide = w.readTaskbarAutoHide();
    const auto swipes = w.readEdgeSwipes();
    std::printf("autohide=%d left=%s right=%s\n", autoHide ? 1 : 0, swipes ? (swipes->left ? "1" : "0") : "?",
                swipes ? (swipes->right ? "1" : "0") : "?");
    if (argc < 2 || std::wstring_view(argv[1]) != L"--flip") return 0;

    const auto step = [](const char* what, bool ok) {
        std::printf("%s: %s\n", what, ok ? "ok" : "FAILED");
        return ok;
    };
    bool ok = step("auto-hide flipped", w.writeTaskbarAutoHide(!autoHide));
    ok = step("auto-hide restored", w.writeTaskbarAutoHide(autoHide)) && ok;
    if (swipes) {
        ok = step("right swipe flipped", w.writeEdgeSwipes({swipes->left, !swipes->right})) && ok;
        ok = step("swipes restored", w.writeEdgeSwipes(*swipes)) && ok;
    }
    return ok ? 0 : 1;
}
```

Append to `src/core/CMakeLists.txt`:

```cmake
target_sources(metro11_core PRIVATE system.cpp)
add_executable(system_check system_check.cpp)
target_link_libraries(system_check PRIVATE metro11_core)
```

- [ ] **Step 3: Build, then check on the device**

1. Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`.
   Expected: `100% tests passed, 0 tests failed out of 9`.
2. Run `build\arm64-debug\src\core\system_check.exe`.
   Expected: one line with the user's current values. Plan 1 left the edge swipes at `left=1 right=1`. Note the `autohide` value.
3. Tell the user that the taskbar will hide and come back once. Then run `build\arm64-debug\src\core\system_check.exe --flip`.
   Expected: four `ok` lines and exit code 0.
4. Run it again without `--flip`.
   Expected: the same values as in item 2.

- [ ] **Step 4: Commit**

```bash
git add src/core
git commit -m "core: switch taskbar auto-hide and Windows' edge swipes for real"
```

### Task 5: The app: tray icon, mode and autostart

**Files:**
- Create: `src/app/CMakeLists.txt`, `src/app/main.cpp`, `src/app/app.h`, `src/app/app.cpp`, `src/app/tray.h`, `src/app/tray.cpp`
- Modify: `src/CMakeLists.txt` (append `add_subdirectory(app)`)

**Interfaces:**
- Consumes: `Settings`, `LoadSettings`, `SaveSettings`, `SettingsPath` (Task 2); `EnterMode`, `ExitMode`, `BackupPath`, `RealWindowsSettings` (Tasks 3–4); `ExePath`, `Log` (Task 1).
- Produces:
  - `app.h`: `inline constexpr wchar_t kAppWindowClass[] = L"metro11-app";` and `int RunApp();`. The watchdog (Task 6) finds the app's hidden top-level window by that class. A normal quit returns 0.
  - The `metro11` executable target (WIN32 subsystem). Task 6 changes `main.cpp`; Task 8 adds `maximizer.cpp`.
  - `tray.h`: the `Tray` class, below.

- [ ] **Step 1: Write `src/app/tray.h` and `src/app/tray.cpp`**

`src/app/tray.h`:

```cpp
#pragma once
#include <windows.h>
#include <shellapi.h>

// The notification-area icon: a 2x2 tile glyph of our own, drawn at the taskbar's DPI.
class Tray {
public:
    void Add(HWND owner, UINT callbackMessage);   // again after Explorer restarts
    void SetTip(const wchar_t* tip);
    void Notify(const wchar_t* title, const wchar_t* text);   // a one-off Windows notification
    void Remove();

private:
    NOTIFYICONDATAW Data() const;
    HWND owner_ = nullptr;
    HICON icon_ = nullptr;
    wchar_t tip_[128] = L"metro11";
};
```

`src/app/tray.cpp`:

```cpp
#include "tray.h"
#include <algorithm>
#include <cwchar>
#include <vector>

namespace {
// Four squares in a 2x2 grid, in Windows blue, which shows on light and dark taskbars alike.
HICON DrawTileIcon(int size) {
    BITMAPV5HEADER h{};
    h.bV5Size = sizeof h;
    h.bV5Width = size;
    h.bV5Height = -size;   // top-down
    h.bV5Planes = 1;
    h.bV5BitCount = 32;
    h.bV5Compression = BI_BITFIELDS;
    h.bV5RedMask = 0x00FF0000;
    h.bV5GreenMask = 0x0000FF00;
    h.bV5BlueMask = 0x000000FF;
    h.bV5AlphaMask = 0xFF000000;
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HBITMAP color = CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&h), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!color) return nullptr;
    auto* pixels = static_cast<DWORD*>(bits);
    const int gap = std::max(1, size / 8), tile = (size - gap) / 2;
    const auto inTile = [&](int v) { return v < tile || (v >= tile + gap && v < 2 * tile + gap); };
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x) pixels[y * size + x] = inTile(x) && inTile(y) ? 0xFF0078D7 : 0;
    std::vector<BYTE> maskBits(size_t((size + 15) / 16) * 2 * size, 0);   // rows are WORD-aligned
    const HBITMAP mask = CreateBitmap(size, size, 1, 1, maskBits.data());
    ICONINFO info{TRUE, 0, 0, mask, color};
    const HICON icon = CreateIconIndirect(&info);
    DeleteObject(mask);
    DeleteObject(color);
    return icon;
}
}   // namespace

NOTIFYICONDATAW Tray::Data() const {
    NOTIFYICONDATAW nid{sizeof nid};
    nid.hWnd = owner_;
    nid.uID = 1;
    return nid;
}

void Tray::Add(HWND owner, UINT callbackMessage) {
    owner_ = owner;
    if (icon_) DestroyIcon(icon_);
    icon_ = DrawTileIcon(GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForWindow(owner)));
    NOTIFYICONDATAW nid = Data();
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = callbackMessage;
    nid.hIcon = icon_;
    wcsncpy_s(nid.szTip, tip_, _TRUNCATE);
    Shell_NotifyIconW(NIM_ADD, &nid);
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
}

void Tray::SetTip(const wchar_t* tip) {
    wcsncpy_s(tip_, tip, _TRUNCATE);
    NOTIFYICONDATAW nid = Data();
    nid.uFlags = NIF_TIP | NIF_SHOWTIP;
    wcsncpy_s(nid.szTip, tip_, _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void Tray::Notify(const wchar_t* title, const wchar_t* text) {
    NOTIFYICONDATAW nid = Data();
    nid.uFlags = NIF_INFO;
    wcsncpy_s(nid.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(nid.szInfo, text, _TRUNCATE);
    nid.dwInfoFlags = NIIF_WARNING;
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void Tray::Remove() {
    NOTIFYICONDATAW nid = Data();
    Shell_NotifyIconW(NIM_DELETE, &nid);
    if (icon_) DestroyIcon(icon_);
    icon_ = nullptr;
}
```

- [ ] **Step 2: Write `src/app/app.h`, `src/app/app.cpp` and `src/app/main.cpp`**

`src/app/app.h`:

```cpp
#pragma once

inline constexpr wchar_t kAppWindowClass[] = L"metro11-app";   // the watchdog finds the app's window by this class

// The app: hidden window, tray icon, Windows 8 mode. Returns 0 when the user quits.
int RunApp();
```

`src/app/app.cpp`:

```cpp
#include "app.h"
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <string>
#include "files.h"
#include "mode.h"
#include "settings.h"
#include "tray.h"

namespace {
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kCmdToggleMode = 1, kCmdQuit = 2;
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

UINT g_taskbarCreated = 0;
Settings g_settings;
Tray g_tray;

// First run: start with Windows (HKCU Run key). Later: keep an existing entry pointing at this exe, in case
// the folder moved. An entry the user deleted stays deleted.
void UpdateAutostart(bool firstRun) {
    const std::wstring command = L"\"" + ExePath() + L"\"";
    wchar_t current[MAX_PATH + 3] = L"";
    DWORD size = sizeof current;
    const bool exists =
        RegGetValueW(HKEY_CURRENT_USER, kRunKey, L"metro11", RRF_RT_REG_SZ, nullptr, current, &size) == ERROR_SUCCESS;
    if ((firstRun && !exists) || (exists && command != current))
        RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, L"metro11", REG_SZ, command.c_str(),
                        DWORD((command.size() + 1) * sizeof(wchar_t)));
}

void UpdateTip() {
    g_tray.SetTip(g_settings.mode ? L"metro11: Windows 8 mode is on" : L"metro11: Windows 8 mode is off");
}

void EnterModeNow() {
    const EnterResult r = EnterMode(RealWindowsSettings(), BackupPath());
    Log("app: enter mode, ok=%d edgeSwipesOff=%d", r.ok, r.edgeSwipesOff);
    if (!r.ok)
        g_tray.Notify(L"Windows 8 mode didn't start", L"metro11 couldn't save Windows' own settings, so it changed nothing.");
    else if (!r.edgeSwipesOff)
        g_tray.Notify(L"Windows' edge swipes are still on",
                      L"metro11 can't switch them off on this Windows version. "
                      L"Turn them off in Settings > Bluetooth & devices > Touch.");
}

void ExitModeNow() { Log("app: exit mode, ok=%d", ExitMode(RealWindowsSettings(), BackupPath())); }

void ShowMenu(HWND hwnd, POINT at) {
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kCmdToggleMode, g_settings.mode ? L"Exit Windows 8 mode" : L"Enter Windows 8 mode");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdQuit, L"Quit");
    SetForegroundWindow(hwnd);   // so the menu closes when the user clicks elsewhere
    const UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
    const UINT cmd = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN | align, at.x, at.y, hwnd, nullptr);
    DestroyMenu(menu);
    if (cmd == kCmdToggleMode) {
        g_settings.mode = !g_settings.mode;
        SaveSettings(SettingsPath(), g_settings);
        g_settings.mode ? EnterModeNow() : ExitModeNow();
        UpdateTip();
    } else if (cmd == kCmdQuit) {
        if (g_settings.mode) ExitModeNow();   // "stop for now": the setting stays, so the next start enters again
        PostQuitMessage(0);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == kTrayMessage) {
        switch (LOWORD(lp)) {
        case WM_CONTEXTMENU:
        case NIN_SELECT:
        case NIN_KEYSELECT:
            ShowMenu(hwnd, {GET_X_LPARAM(wp), GET_Y_LPARAM(wp)});
            break;
        }
        return 0;
    }
    if (g_taskbarCreated && msg == g_taskbarCreated) {   // Explorer restarted
        Log("app: Explorer restarted");
        g_tray.Add(hwnd, kTrayMessage);
        const WindowsSettings w = RealWindowsSettings();
        if (g_settings.mode && !w.readTaskbarAutoHide()) w.writeTaskbarAutoHide(true);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
}   // namespace

int RunApp() {
    CreateMutexW(nullptr, FALSE, L"Local\\metro11-app");   // held until the process ends
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    const LoadedSettings loaded = LoadSettings(SettingsPath());
    g_settings = loaded.settings;
    if (!loaded.existed) SaveSettings(SettingsPath(), g_settings);
    UpdateAutostart(!loaded.existed);
    Log("app: start, mode=%d firstRun=%d", g_settings.mode, !loaded.existed);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kAppWindowClass;
    RegisterClassW(&wc);
    const HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, kAppWindowClass, L"metro11", WS_POPUP, 0, 0, 0, 0, nullptr,
                                      nullptr, wc.hInstance, nullptr);
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    g_tray.Add(hwnd, kTrayMessage);
    UpdateTip();
    if (g_settings.mode) EnterModeNow();
    else if (std::filesystem::exists(BackupPath())) ExitModeNow();   // an earlier run left Windows changed

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_tray.Remove();
    Log("app: quit");
    return 0;
}
```

`src/app/main.cpp`. Task 6 adds the watchdog role.

```cpp
#include <windows.h>
#include "app.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    return RunApp();
}
```

`src/app/CMakeLists.txt`:

```cmake
add_executable(metro11 WIN32 main.cpp app.cpp tray.cpp)
target_link_libraries(metro11 PRIVATE metro11_core)
```

Append `add_subdirectory(app)` to `src/CMakeLists.txt`.

- [ ] **Step 3: Build, then check on the device**

1. Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`.
   Expected: `100% tests passed, 0 tests failed out of 9`.
2. Make sure `%LOCALAPPDATA%\metro11` has no `settings.json` and no `stock-backup.txt`. Run `system_check.exe` and note the stock values.
3. Tell the user that Windows 8 mode is about to turn on, then start the app from the repo root in PowerShell:
   `Start-Process build\arm64-debug\src\app\metro11.exe`
   Expected:
   - `system_check.exe` prints `autohide=1 left=0 right=0`.
   - `stock-backup.txt` holds the values from item 2.
   - `settings.json` is `{"version":1,"mode":true,"maximizeExclusions":[]}` (key order may differ).
   - `reg query HKCU\Software\Microsoft\Windows\CurrentVersion\Run /v metro11` shows this exe.
4. Ask the user to find the blue tile icon in the notification area, click it, choose "Exit Windows 8 mode", then swipe in from the right edge.
   Expected:
   - The menu showed "Exit Windows 8 mode", a separator and "Quit".
   - The swipe opens Notification Center.
   - `system_check.exe` shows the stock values; there is no backup file; `settings.json` has `"mode":false`.
5. Ask the user to choose "Enter Windows 8 mode".
   Expected: `autohide=1 left=0 right=0` again.
6. Ask the user to choose "Quit".
   Expected:
   - No `metro11.exe` process.
   - `system_check.exe` shows the stock values; no backup file.
   - `settings.json` still has `"mode":true`.
7. Clean up, so that Task 10 sees a first run again:
   - `reg delete HKCU\Software\Microsoft\Windows\CurrentVersion\Run /v metro11 /f`
   - Delete `%LOCALAPPDATA%\metro11\settings.json`.

- [ ] **Step 4: Commit**

```bash
git add src
git commit -m "app: add tray icon, Windows 8 mode on/off and autostart"
```

### Task 6: Watchdog

**Files:**
- Create: `src/core/crash_loop.h`, `src/core/crash_loop.cpp`, `src/core/crash_loop_test.cpp`, `src/app/watchdog.h`, `src/app/watchdog.cpp`
- Modify: `src/core/CMakeLists.txt`, `src/app/CMakeLists.txt`, `src/app/main.cpp`

**Interfaces:**
- Consumes:
  - `kAppWindowClass`, `RunApp` (Task 5).
  - `ExitMode`, `BackupPath`, `RealWindowsSettings` (Tasks 3–4).
  - `LoadSettings`, `SaveSettings`, `SettingsPath` (Task 2).
  - `ExePath`, `Log`, `RotateLog` (Task 1).
- Produces:
  - `bool IsCrashLoop(const std::vector<uint64_t>& crashTimesMs);`
  - `int RunWatchdog();`
  - `metro11.exe` started without arguments is the watchdog; started with `--app` it is the app.

- [ ] **Step 1: Write the failing test `src/core/crash_loop_test.cpp`**

```cpp
#include "check.h"
#include "crash_loop.h"

int main() {
    constexpr uint64_t s = 1000;
    CHECK(!IsCrashLoop({}));
    CHECK(!IsCrashLoop({0, 10 * s}));
    CHECK(IsCrashLoop({0, 10 * s, 20 * s}));
    CHECK(IsCrashLoop({0, 150 * s, 300 * s}));            // exactly 5 minutes
    CHECK(!IsCrashLoop({0, 150 * s, 301 * s}));
    CHECK(IsCrashLoop({0, 400 * s, 450 * s, 500 * s}));   // the last three count
}
```

- [ ] **Step 2: Add the header, an empty `crash_loop.cpp` and the test target, then run the test to see it fail**

`src/core/crash_loop.h`:

```cpp
#pragma once
#include <cstdint>
#include <vector>

// The watchdog gives up after 3 crashes within 5 minutes (spec section 8).
inline constexpr size_t kCrashLoopCrashes = 3;
inline constexpr uint64_t kCrashLoopWindowMs = 5 * 60 * 1000;
// crashTimesMs ascending. True once the last kCrashLoopCrashes of them fit within kCrashLoopWindowMs.
bool IsCrashLoop(const std::vector<uint64_t>& crashTimesMs);
```

Append to `src/core/CMakeLists.txt`:

```cmake
target_sources(metro11_core PRIVATE crash_loop.cpp)
metro11_test(crash_loop_test)
```

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved external `IsCrashLoop`.

- [ ] **Step 3: Implement `src/core/crash_loop.cpp`, then run the tests to see them pass**

```cpp
#include "crash_loop.h"

bool IsCrashLoop(const std::vector<uint64_t>& t) {
    return t.size() >= kCrashLoopCrashes && t.back() - t[t.size() - kCrashLoopCrashes] <= kCrashLoopWindowMs;
}
```

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 10`

- [ ] **Step 4: Write `src/app/watchdog.h`, `src/app/watchdog.cpp`, and the role switch in `main.cpp`**

`src/app/watchdog.h`:

```cpp
#pragma once

// Starts metro11.exe --app and keeps it running. Returns when the app quits or after a crash loop.
int RunWatchdog();
```

`src/app/watchdog.cpp`:

```cpp
#include "watchdog.h"
#include <windows.h>
#include <string>
#include <vector>
#include "app.h"
#include "crash_loop.h"
#include "files.h"
#include "mode.h"
#include "settings.h"

namespace {
constexpr DWORD kCheckMs = 5000;   // how often the app's window is asked to answer
constexpr UINT kReplyMs = 5000;    // how long it gets
constexpr int kHungChecks = 2;     // unanswered checks in a row before the app counts as hung
constexpr UINT kHungExitCode = 0xE11D;

HWND FindAppWindow(DWORD pid) {
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, kAppWindowClass, nullptr)) != nullptr;) {
        DWORD owner = 0;
        GetWindowThreadProcessId(w, &owner);
        if (owner == pid) return w;
    }
    return nullptr;
}

// Waits for the app to exit. If its window stops answering, kills it. Returns the exit code.
DWORD Supervise(const PROCESS_INFORMATION& app) {
    int unanswered = 0;
    while (WaitForSingleObject(app.hProcess, kCheckMs) == WAIT_TIMEOUT) {
        const HWND w = FindAppWindow(app.dwProcessId);
        if (!w) continue;   // still starting
        DWORD_PTR ignored = 0;
        if (SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, kReplyMs, &ignored)) {
            unanswered = 0;
        } else if (++unanswered >= kHungChecks) {
            Log("watchdog: the app isn't responding, killing it");
            TerminateProcess(app.hProcess, kHungExitCode);
            WaitForSingleObject(app.hProcess, 5000);
        }
    }
    DWORD code = 1;
    GetExitCodeProcess(app.hProcess, &code);
    return code;
}

void GiveUp() {
    const bool restored = ExitMode(RealWindowsSettings(), BackupPath());
    LoadedSettings s = LoadSettings(SettingsPath());
    s.settings.mode = false;   // the next start comes back with the mode off
    SaveSettings(SettingsPath(), s.settings);
    Log("watchdog: crash loop; Windows restored=%d; stopping", restored);
    MessageBoxW(nullptr,
                L"metro11 crashed 3 times in 5 minutes, so it stopped.\n\n"
                L"Windows' own taskbar and edge-swipe settings are back. The next time metro11 starts, "
                L"Windows 8 mode is off; turn it on from the tray icon.",
                L"metro11", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
}
}   // namespace

int RunWatchdog() {
    CreateMutexW(nullptr, FALSE, L"Local\\metro11");   // held until the process ends
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    RotateLog();
    Log("watchdog: start");
    std::wstring commandLine = L"\"" + ExePath() + L"\" --app";
    std::vector<uint64_t> crashes;
    for (;;) {
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION app{};
        if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &app)) {
            Log("watchdog: can't start the app (error %lu)", GetLastError());
            return 1;
        }
        CloseHandle(app.hThread);
        const DWORD code = Supervise(app);
        CloseHandle(app.hProcess);
        if (code == 0 || GetSystemMetrics(SM_SHUTTINGDOWN)) {   // quit, or sign-out/shutdown
            Log("watchdog: the app ended (0x%lx); stopping", code);
            return 0;
        }
        Log("watchdog: the app crashed (0x%lx)", code);
        crashes.push_back(GetTickCount64());
        if (IsCrashLoop(crashes)) {
            GiveUp();
            return 1;
        }
        Sleep(1000);
    }
}
```

Replace `src/app/main.cpp`:

```cpp
#include <windows.h>
#include <shellapi.h>
#include <string_view>
#include "app.h"
#include "watchdog.h"

// Started plainly, metro11.exe is the watchdog; it starts itself again with --app as the app.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const bool app = argv && argc > 1 && std::wstring_view(argv[1]) == L"--app";
    LocalFree(argv);
    return app ? RunApp() : RunWatchdog();
}
```

In `src/app/CMakeLists.txt`, the sources line becomes:

```cmake
add_executable(metro11 WIN32 main.cpp app.cpp tray.cpp watchdog.cpp)
```

- [ ] **Step 5: Build, then check on the device**

Run the PowerShell commands below from the repo root. They use these three snippets:

```powershell
# start the watchdog
Start-Process build\arm64-debug\src\app\metro11.exe
# list metro11 processes
Get-CimInstance Win32_Process -Filter "Name='metro11.exe'" | Select-Object ProcessId, CommandLine
# kill the app process (not the watchdog)
Get-CimInstance Win32_Process -Filter "Name='metro11.exe'" | Where-Object CommandLine -like '*--app*' | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }
```

1. Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`.
   Expected: `100% tests passed, 0 tests failed out of 10`.
2. Tell the user that Windows 8 mode is about to turn on. Start the watchdog, then list the processes.
   Expected: two processes, one ending in `--app`. `system_check.exe` prints `autohide=1 left=0 right=0`.
3. Start the watchdog again.
   Expected: still two processes and one tray icon.
4. Kill the app process.
   Expected:
   - Within 2 s, a new `--app` process.
   - The log has `the app crashed`.
   - `system_check.exe` still prints `autohide=1 left=0 right=0`.
   - `stock-backup.txt` still holds the stock values (Review Focus 2).
5. Suspend the app process:

   ```powershell
   Add-Type -Name N -Namespace W -MemberDefinition '[DllImport("ntdll.dll")] public static extern int NtSuspendProcess(IntPtr h);'
   $app = Get-CimInstance Win32_Process -Filter "Name='metro11.exe'" | Where-Object CommandLine -like '*--app*'
   [W.N]::NtSuspendProcess((Get-Process -Id $app.ProcessId).Handle)
   ```

   Expected: within 20 s the log has `the app isn't responding`, and a new `--app` process runs.
6. Ask the user to choose Quit in the tray menu.
   Expected:
   - No `metro11.exe` processes.
   - `system_check.exe` shows the stock values.
   - The log ends with `the app ended (0x0); stopping`.
7. Start the watchdog again, then kill the app process three times, about 3 s apart. `[Review Focus 3]`
   Expected:
   - The notice "metro11 crashed 3 times in 5 minutes…" appears; ask the user to close it.
   - No `metro11.exe` processes.
   - `system_check.exe` shows the stock values.
   - `settings.json` has `"mode":false`.
8. Start the watchdog once more.
   Expected:
   - The tray icon; `system_check.exe` shows the stock values (the mode is off).
   - Ask the user to choose Enter Windows 8 mode, then Quit. Afterwards `settings.json` has `"mode":true`.
9. Clean up as in Task 5, Step 3, item 7.

- [ ] **Step 6: Commit**

```bash
git add src
git commit -m "app: add a watchdog that restarts the app and stops after a crash loop"
```

### Task 7: Forced-maximize rules

**Files:**
- Create: `src/core/window_rules.h`, `src/core/window_rules.cpp`, `src/core/window_rules_test.cpp`
- Modify: `src/core/CMakeLists.txt`

**Interfaces:**
- Produces: `window_rules.h`, below. Window handles are passed as `uintptr_t`, so the header needs no `windows.h`.

```cpp
struct WindowFacts {   // full definition with defaults in Step 2
    bool visible, cloaked, child, owned, toolWindow, sizable, maximizeBox, minimized, maximized, arranged, coversMonitor, ours;
    std::wstring className, exe;
};
bool IsManaged(const WindowFacts& w, const std::vector<std::wstring>& exclusions);
bool NeedsMaximize(const WindowFacts& w, const std::vector<std::wstring>& exclusions);
class FightGuard { public: bool Allow(uintptr_t window, uint64_t nowMs); void Forget(uintptr_t window); };
```

- [ ] **Step 1: Write the failing test `src/core/window_rules_test.cpp`**

`[Review Focus 4]`

```cpp
#include "check.h"
#include "window_rules.h"

int main() {
    const WindowFacts normal{.className = L"Notepad", .exe = L"notepad.exe"};
    const std::vector<std::wstring> none;
    CHECK(IsManaged(normal, none) && NeedsMaximize(normal, none));

    auto with = [&](auto change) {
        WindowFacts f = normal;
        change(f);
        return f;
    };
    // not main windows
    CHECK(!IsManaged(with([](WindowFacts& f) { f.visible = false; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.cloaked = true; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.child = true; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.owned = true; }), none));        // dialogs
    CHECK(!IsManaged(with([](WindowFacts& f) { f.toolWindow = true; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.sizable = false; }), none));     // fixed size
    CHECK(!IsManaged(with([](WindowFacts& f) { f.maximizeBox = false; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.ours = true; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.className = L"Shell_TrayWnd"; }), none));
    CHECK(!IsManaged(normal, {L"NOTEPAD.EXE"}));   // excluded, any case
    CHECK(IsManaged(normal, {L"vlc.exe"}));

    // managed, but already as it should be
    CHECK(!NeedsMaximize(with([](WindowFacts& f) { f.minimized = true; }), none));
    CHECK(!NeedsMaximize(with([](WindowFacts& f) { f.maximized = true; }), none));
    CHECK(!NeedsMaximize(with([](WindowFacts& f) { f.arranged = true; }), none));   // snapped
    CHECK(!NeedsMaximize(with([](WindowFacts& f) { f.coversMonitor = true; }), none));

    // give up after 3 attempts within 5 s, until the window closes
    FightGuard g;
    CHECK(g.Allow(1, 0) && g.Allow(1, 1000) && g.Allow(1, 2000));
    CHECK(!g.Allow(1, 3000));
    CHECK(!g.Allow(1, 60000));   // stays given up
    CHECK(g.Allow(2, 3000));     // other windows are unaffected
    g.Forget(1);
    CHECK(g.Allow(1, 70000));
    FightGuard spread;           // attempts spread out are fine
    CHECK(spread.Allow(7, 0) && spread.Allow(7, 6000) && spread.Allow(7, 12000) && spread.Allow(7, 18000));
}
```

- [ ] **Step 2: Add the header, an empty `window_rules.cpp` and the test target, then run the test to see it fail**

`src/core/window_rules.h`:

```cpp
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// What forced maximize needs to know about a top-level window (gathered in src/app/maximizer.cpp).
struct WindowFacts {
    bool visible = true, cloaked = false;
    bool child = false, owned = false, toolWindow = false;
    bool sizable = true, maximizeBox = true;   // WS_THICKFRAME, WS_MAXIMIZEBOX
    bool minimized = false, maximized = false;
    bool arranged = false;                     // snapped by Windows (IsWindowArranged)
    bool coversMonitor = false;                // full screen, e.g. a browser after F11
    bool ours = false;
    std::wstring className, exe;               // exe: the file name, e.g. L"notepad.exe"
};

// Spec 9.8: only resizable main windows are managed: top-level, visible, unowned, not a tool window,
// resizable with a maximize box, not cloaked, not ours, not shell UI. `exclusions` are exe names, any case.
bool IsManaged(const WindowFacts& w, const std::vector<std::wstring>& exclusions);
// A managed window shown normally: not minimized, maximized, snapped or full screen.
bool NeedsMaximize(const WindowFacts& w, const std::vector<std::wstring>& exclusions);

// Never fight an app: a window that undoes our maximize 3 times within 5 s is given up on until it closes.
class FightGuard {
public:
    bool Allow(uintptr_t window, uint64_t nowMs);   // true, and counted, if we may maximize it now
    void Forget(uintptr_t window);                  // the window closed

private:
    std::unordered_map<uintptr_t, std::vector<uint64_t>> attempts_;
    std::unordered_set<uintptr_t> gaveUp_;
};
```

Append to `src/core/CMakeLists.txt`:

```cmake
target_sources(metro11_core PRIVATE window_rules.cpp)
metro11_test(window_rules_test)
```

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved externals for `IsManaged`, `NeedsMaximize` and `FightGuard`.

- [ ] **Step 3: Implement `src/core/window_rules.cpp`, then run the tests to see them pass**

```cpp
#include "window_rules.h"
#include <windows.h>
#include <algorithm>
#include <iterator>

namespace {
// Shell windows that can look like main windows.
constexpr const wchar_t* kShellClasses[] = {
    L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"Progman", L"WorkerW", L"Windows.UI.Core.CoreWindow",
    L"XamlExplorerHostIslandWindow", L"MultitaskingViewFrame", L"ForegroundStaging",
};

bool SameText(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), int(a.size()), b.c_str(), int(b.size()), TRUE) == CSTR_EQUAL;
}
}   // namespace

bool IsManaged(const WindowFacts& w, const std::vector<std::wstring>& exclusions) {
    const bool shell = std::any_of(std::begin(kShellClasses), std::end(kShellClasses),
                                   [&](const wchar_t* c) { return w.className == c; });
    const bool excluded =
        std::any_of(exclusions.begin(), exclusions.end(), [&](const std::wstring& e) { return SameText(e, w.exe); });
    return w.visible && !w.cloaked && !w.child && !w.owned && !w.toolWindow && w.sizable && w.maximizeBox && !w.ours &&
           !shell && !excluded;
}

bool NeedsMaximize(const WindowFacts& w, const std::vector<std::wstring>& exclusions) {
    return IsManaged(w, exclusions) && !w.minimized && !w.maximized && !w.arranged && !w.coversMonitor;
}

bool FightGuard::Allow(uintptr_t window, uint64_t nowMs) {
    if (gaveUp_.contains(window)) return false;
    std::vector<uint64_t>& times = attempts_[window];
    std::erase_if(times, [&](uint64_t t) { return nowMs - t > 5000; });
    if (times.size() >= 3) {
        gaveUp_.insert(window);
        attempts_.erase(window);
        return false;
    }
    times.push_back(nowMs);
    return true;
}

void FightGuard::Forget(uintptr_t window) {
    attempts_.erase(window);
    gaveUp_.erase(window);
}
```

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 11`

- [ ] **Step 4: Commit**

```bash
git add src/core
git commit -m "core: add forced-maximize window rules and fight guard"
```

### Task 8: Forced maximize

**Files:**
- Create: `src/app/maximizer.h`, `src/app/maximizer.cpp`
- Modify: `src/app/app.cpp`, `src/app/CMakeLists.txt`

**Interfaces:**
- Consumes: `WindowFacts`, `NeedsMaximize`, `FightGuard` (Task 7); `Log` (Task 1); `EnterModeNow`, `ExitModeNow` in `app.cpp` (Task 5).
- Produces:
  - `void StartMaximizer(const std::vector<std::wstring>& exclusions);` installs the hooks and maximizes the windows already open. A second call does nothing.
  - `void StopMaximizer();`
  - Both must be called on the app's UI thread, which runs the message loop.

- [ ] **Step 1: Write `src/app/maximizer.h` and `src/app/maximizer.cpp`**

`src/app/maximizer.h`:

```cpp
#pragma once
#include <string>
#include <vector>

// Forced maximize (spec 9.8) while Windows 8 mode is on. Starting also maximizes the windows already open.
void StartMaximizer(const std::vector<std::wstring>& exclusions);
void StopMaximizer();
```

`src/app/maximizer.cpp`:

```cpp
#include "maximizer.h"
#include <windows.h>
#include <dwmapi.h>
#include <filesystem>
#include <unordered_map>
#include "files.h"
#include "window_rules.h"

namespace {
std::vector<HWINEVENTHOOK> g_hooks;
std::vector<std::wstring> g_exclusions;
std::unordered_map<HWND, std::wstring> g_exeNames;   // per window: a window's process doesn't change
FightGuard g_guard;
HWND g_moving = nullptr;   // the window in a move or resize, if any

std::wstring ExeName(HWND w) {
    if (const auto it = g_exeNames.find(w); it != g_exeNames.end()) return it->second;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    std::wstring name;
    if (const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t path[MAX_PATH];
        DWORD size = MAX_PATH;
        if (QueryFullProcessImageNameW(process, 0, path, &size)) name = std::filesystem::path(path).filename().wstring();
        CloseHandle(process);
    }
    return g_exeNames[w] = name;
}

WindowFacts Facts(HWND w) {
    const LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE), ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    WindowFacts f;
    f.visible = IsWindowVisible(w) != FALSE;
    BOOL cloaked = FALSE;
    f.cloaked = SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked;
    f.child = (style & WS_CHILD) != 0;
    f.owned = GetWindow(w, GW_OWNER) != nullptr;
    f.toolWindow = (ex & WS_EX_TOOLWINDOW) != 0;
    f.sizable = (style & WS_THICKFRAME) != 0;
    f.maximizeBox = (style & WS_MAXIMIZEBOX) != 0;
    f.minimized = IsIconic(w) != FALSE;
    f.maximized = IsZoomed(w) != FALSE;
    f.arranged = IsWindowArranged(w) != FALSE;
    MONITORINFO mi{sizeof mi};
    RECT r{};
    f.coversMonitor = GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi) && GetWindowRect(w, &r) &&
                      r.left <= mi.rcMonitor.left && r.top <= mi.rcMonitor.top && r.right >= mi.rcMonitor.right &&
                      r.bottom >= mi.rcMonitor.bottom;
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    f.ours = pid == GetCurrentProcessId();
    wchar_t className[256] = L"";
    GetClassNameW(w, className, 256);
    f.className = className;
    return f;
}

void MaybeMaximize(HWND w) {
    WindowFacts f = Facts(w);
    if (!NeedsMaximize(f, {})) return;   // the cheap checks first: the exe name needs a process handle
    f.exe = ExeName(w);
    if (!NeedsMaximize(f, g_exclusions) || !g_guard.Allow(uintptr_t(w), GetTickCount64())) return;
    Log("maximize: %ls (%ls)", f.exe.c_str(), f.className.c_str());
    ShowWindowAsync(w, SW_MAXIMIZE);   // async, so a hung app can't block us; maximizes on the window's monitor
}

void CALLBACK OnEvent(HWINEVENTHOOK, DWORD event, HWND w, LONG object, LONG child, DWORD, DWORD) {
    if (!w || object != OBJID_WINDOW || child != CHILDID_SELF || GetAncestor(w, GA_ROOT) != w) return;
    switch (event) {
    case EVENT_SYSTEM_MOVESIZESTART:
        g_moving = w;
        return;
    case EVENT_SYSTEM_MOVESIZEEND:   // a move or resize that didn't end in a snap ends maximized
        g_moving = nullptr;
        break;
    case EVENT_OBJECT_DESTROY:
        g_guard.Forget(uintptr_t(w));
        g_exeNames.erase(w);
        return;
    case EVENT_OBJECT_SHOW:             // a window appears
    case EVENT_SYSTEM_MINIMIZEEND:      // restored from the taskbar
    case EVENT_OBJECT_LOCATIONCHANGE:   // restored down, or resized by its app
        if (w == g_moving) return;
        break;
    default:
        return;
    }
    MaybeMaximize(w);
}
}   // namespace

void StartMaximizer(const std::vector<std::wstring>& exclusions) {
    if (!g_hooks.empty()) return;
    g_exclusions = exclusions;
    const auto hook = [](DWORD first, DWORD last) {
        g_hooks.push_back(
            SetWinEventHook(first, last, nullptr, OnEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS));
    };
    hook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MOVESIZEEND);
    hook(EVENT_SYSTEM_MINIMIZEEND, EVENT_SYSTEM_MINIMIZEEND);
    hook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_SHOW);
    hook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE);
    EnumWindows([](HWND w, LPARAM) -> BOOL { MaybeMaximize(w); return TRUE; }, 0);
}

void StopMaximizer() {
    for (const HWINEVENTHOOK h : g_hooks) UnhookWinEvent(h);
    g_hooks.clear();
    g_exeNames.clear();
    g_guard = FightGuard{};
    g_moving = nullptr;
}
```

- [ ] **Step 2: Wire it into `src/app/app.cpp` and the build**

- Add `#include "maximizer.h"`.
- `EnterModeNow()` starts forced maximize as its last line. Forced maximize is part of the mode even when Windows' settings couldn't be saved:

```cpp
void EnterModeNow() {
    const EnterResult r = EnterMode(RealWindowsSettings(), BackupPath());
    Log("app: enter mode, ok=%d edgeSwipesOff=%d", r.ok, r.edgeSwipesOff);
    if (!r.ok)
        g_tray.Notify(L"Windows 8 mode didn't start", L"metro11 couldn't save Windows' own settings, so it changed nothing.");
    else if (!r.edgeSwipesOff)
        g_tray.Notify(L"Windows' edge swipes are still on",
                      L"metro11 can't switch them off on this Windows version. "
                      L"Turn them off in Settings > Bluetooth & devices > Touch.");
    StartMaximizer(g_settings.maximizeExclusions);
}
```

- `ExitModeNow()` stops forced maximize first:

```cpp
void ExitModeNow() {
    StopMaximizer();   // open windows stay maximized (spec 9.1)
    Log("app: exit mode, ok=%d", ExitMode(RealWindowsSettings(), BackupPath()));
}
```

`src/app/CMakeLists.txt` becomes:

```cmake
add_executable(metro11 WIN32 main.cpp app.cpp tray.cpp watchdog.cpp maximizer.cpp)
target_link_libraries(metro11 PRIVATE metro11_core dwmapi)
```

- [ ] **Step 3: Build, then check on the device**

1. Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`.
   Expected: `100% tests passed, 0 tests failed out of 11`.
2. Tell the user that open windows will be maximized. Start the watchdog as in Task 6.
   Expected: the user's open main windows are maximized now; each has a `maximize:` line in the log.
3. Ask the user to do each row below and report what they see. For a failing row, read the log, fix the code, rebuild, then repeat the row.

| # | Do | Expect |
| --- | --- | --- |
| M1 | Open Notepad | It opens maximized. |
| M2 | Notepad: restore down (the title-bar button) | Maximized again. |
| M3 | Win+Left on Notepad. Then drag Notepad by its title bar and drop it in the middle of the screen. | It stays snapped. After the drop, it is maximized. |
| M4 | Minimize Notepad, then restore it from the taskbar | It stays minimized until restored, then comes back maximized. |
| M5 | Notepad: File > Save As. Separately, open `winver`. | Neither the dialog nor About Windows is maximized. |
| M6 | Edge: press F11 | Edge stays full screen. |
| M7 | Open Terminal as administrator | It is left as it is (Windows blocks us without the admin helper). |
| M8 | Click Notepad's restore-down button 4 times within 5 s | The fourth restore sticks: metro11 gave up on that window. |
| M9 | Tray > Exit Windows 8 mode, then open a new Notepad window | Open windows stay maximized. The new one opens at its normal size. |

4. Quit from the tray. Add `"notepad.exe"` to `maximizeExclusions` in `settings.json`, start the watchdog, and open Notepad.
   Expected: Notepad is not maximized.
5. Quit. Remove the exclusion. Clean up as in Task 5, Step 3, item 7.

- [ ] **Step 4: Commit**

```bash
git add src/app
git commit -m "app: add forced maximize"
```

### Task 9: CI

**Files:**
- Create: `.github/workflows/build.yml`
- Modify: `scripts/build.ps1`

**Interfaces:**
- Consumes: `scripts/build.ps1 [-Arch arm64|x64] [-Config Debug|Release] [-NoTest]` (Plan 1).
- Produces: a workflow that builds and tests Release on x64 (`windows-latest`) and on ARM64 (`windows-11-arm`), for every push and pull request.

- [ ] **Step 1: Make `scripts/build.ps1` require only the target architecture's C++ tools**

GitHub's ARM64 runner may not have the x64 tools. Replace the `vswhere` call and the check after it:

```powershell
$tools = @{ arm64 = 'Microsoft.VisualStudio.Component.VC.Tools.ARM64'; x64 = 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64' }[$Arch]
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires $tools -property installationPath
if (-not $vs) { throw "No Visual Studio with the $Arch C++ tools found (see plan 1, task 1, step 3)." }
```

- [ ] **Step 2: Write `.github/workflows/build.yml`**

```yaml
name: build

on:
  push:
  pull_request:

jobs:
  build:
    strategy:
      fail-fast: false
      matrix:
        include:
          - arch: x64
            runner: windows-latest
          - arch: arm64
            runner: windows-11-arm
    runs-on: ${{ matrix.runner }}
    steps:
      - uses: actions/checkout@v4
      - name: Build and test (Release)
        run: powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch ${{ matrix.arch }} -Config Release
```

- [ ] **Step 3: Build locally in Release for both architectures**

Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64 -Config Release`, then the same with `-Arch x64`.
Expected, each time: `100% tests passed, 0 tests failed out of 11`.

- [ ] **Step 4: Commit, then push only with the user's OK, and watch CI**

```bash
git add scripts/build.ps1 .github/workflows/build.yml
git commit -m "ci: build and test ARM64 and x64 on GitHub Actions"
```

Ask the user before pushing; the repository is public. After `git push origin main`, watch the newest run:

```bash
gh run watch "$(gh run list --limit 1 --json databaseId -q '.[0].databaseId')" --exit-status
```
Expected: both jobs pass. If the ARM64 runner label is unavailable, take the error to the user rather than dropping ARM64.

### Task 10: Robustness checklist and device session

**Files:**
- Create: `docs/checklists/robustness.md`

**Interfaces:**
- Consumes: everything above; `system_check.exe` (Task 4); the log (Task 1).
- Produces: the checklist that spec section 14 asks for, with this plan's rows and their results. Later plans add their own sections.

- [ ] **Step 1: Write `docs/checklists/robustness.md`**

````markdown
# Robustness checklist

Spec section 11 lists the required behaviour; section 14 asks for this checklist. Run it on the 2-in-1 after each plan that touches a row. Keep the latest result per row, with its date.

Reading the state:
- `build\<preset>\src\core\system_check.exe` prints `autohide=<0|1> left=<0|1> right=<0|1>`: taskbar auto-hide and Windows' own edge swipes.
- `%LOCALAPPDATA%\metro11\` holds:
  - `settings.json`.
  - `stock-backup.txt`, which exists only while the mode has changed Windows.
  - `metro11.log`.
- Processes: `Get-CimInstance Win32_Process -Filter "Name='metro11.exe'" | Select-Object ProcessId, CommandLine`

## App core (plan 2)

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| A1 | First start: no `settings.json`; run `metro11.exe` | Tray icon. `autohide=1 left=0 right=0`. The backup holds the values from before. `settings.json` has `"mode":true`. The HKCU Run value `metro11` points at this exe. | |
| A2 | Tray > Exit Windows 8 mode | The values from before are back; no backup; `"mode":false`. A right-edge swipe opens Notification Center. | |
| A3 | Tray > Enter Windows 8 mode | `autohide=1 left=0 right=0` again. | |
| A4 | Tray > Quit | The values from before are back. No `metro11.exe` running. `"mode":true` is kept. | |
| A5 | Run `metro11.exe` twice | One tray icon; two processes (watchdog and app). | |
| A6 | Kill the app process | A new one within 2 s; the mode stays on; the backup still holds the values from before. | |
| A7 | Suspend the app process | Within 20 s the log says it isn't responding, and a new app process runs. | |
| A8 | Kill the app 3 times within 5 minutes | The notice. The values from before are back; `"mode":false`; no `metro11.exe` running. Started again: tray icon, mode off. | |
| A9 | Restart Explorer: `taskkill /f /im explorer.exe`, then `explorer.exe` | The tray icon comes back; the taskbar still auto-hides. | |
| A10 | Sleep, then wake | Tray icon; `autohide=1 left=0 right=0`. | |
| A11 | Sign out, then sign in | metro11 starts by itself; the taskbar is auto-hidden from the start. | |
| M1–M9 | Plan 2, Task 8, Step 3 | As listed there. | |
````

- [ ] **Step 2: Run the session**

1. Ask the user for about 30 minutes with the 2-in-1.
2. Clean up as in Task 5, Step 3, item 7, so that A1 is a real first run.
3. Run `scripts/build.ps1 -Arch arm64`.
4. Run rows A1–A10 and M1–M9 with the user, using the commands from Tasks 5, 6 and 8.
5. Fill in the Result column with `pass` or `fail: <what happened>`, and the date.
6. For each failure: fix it in the task that owns the code, re-run that task's checks, and re-run the row.

A11 signs the user out, which ends this Claude Code session. Do it last, after Step 3, and ask the user to report the result at the start of the next session.

- [ ] **Step 3: Commit, and decide about autostart**

```bash
git add docs/checklists/robustness.md
git commit -m "docs: add the robustness checklist with plan 2 results"
```

Ask the user whether `metro11` should keep starting at sign-in from this build folder until packaging (Plan 6). If not, run `reg delete HKCU\Software\Microsoft\Windows\CurrentVersion\Run /v metro11 /f`, and quit metro11 from the tray.

---

## After this plan

Next is Plan 3 (edge input, charms and the motion foundation), as listed in Plan 1. It builds on:
- The app's hidden window and message loop.
- The mode switch (`EnterModeNow` / `ExitModeNow`).
- `Log`.

It also deletes `prototypes/edge-spike/`.
