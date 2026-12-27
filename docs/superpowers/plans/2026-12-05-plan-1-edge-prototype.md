# metro11 Plan 1: Build Setup and Edge-Capture Prototype

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Set up the C++ build for ARM64 and x64 on the 2-in-1. Then prove, with a throwaway prototype, that our own thin edge windows can catch Windows 8-style edge swipes there without taking mouse, touchpad or pen clicks.

**Architecture:** A root CMake project with Ninja presets, built by `scripts/build.ps1` inside a Visual Studio developer shell, with tests run by CTest. The throwaway prototype `edge-spike.exe` (a console program in `prototypes/edge-spike/`) does five things:
- Turns off Windows' own left and right edge swipes, after backing up their values.
- Puts thin, topmost, nearly invisible strip windows on the primary monitor's left, right and top edges.
- Classifies touch swipes with a pure `EdgeSwipe` class.
- Shows a Windows.UI.Composition placeholder that follows the finger.
- Logs everything for a device session with the user.

**Tech Stack:** C++20, MSVC (Visual Studio Build Tools 2022 or newer), CMake 3.25+ with Ninja, Windows SDK 10.0.26100 (includes C++/WinRT), Win32 pointer input, Windows.UI.Composition, CTest with a one-macro `CHECK` header.

**Spec:** `docs/superpowers/specs/2026-12-05-metro11-design.md`. This plan exists because of risk 1 in its section 15.

**Where this runs:** on the user's ARM64 2-in-1, with Claude Code running there. Steps that say "Ask the user" need the user's fingers on the touchscreen.

## Global Constraints

- Windows 11 24H2 and newer; ARM64 and x64 builds.
- Runs as a normal user, never elevated. No `uiAccess`, nothing injected into other processes, no network.
- Edge swipes are touch only. "An edge strip must never take a mouse, touchpad or pen click."
- "Strips are as thin as the touchscreen allows"; "a strip stays well under a scrollbar's width."
- Never use the `AllowEdgeSwipe` policy.
- Record a Windows setting's original value before changing it, and restore it on exit.
- Main easing curve `cubic-bezier(0.1, 0.9, 0.2, 1)`; edge UI in and out 367 ms.
- Distances are effective pixels (DIPs, 96 per inch at 100% scale). The process is per-monitor DPI aware (v2).
- `prototypes/edge-spike/` is throwaway: minimal tests, and it is deleted when the real edge input lands (Plan 3).

## Review Focus

1. **A second `edge-spike.exe` starts while one runs.** It must not overwrite the backup of Windows' original values; otherwise "restore" writes zeros. Test in Task 3; single-instance mutex in Task 4.
2. **The prototype is killed while Windows' swipes are off.** `edge-spike.exe --restore` must bring them back. Test in Task 3; device check C12 in Task 6.
3. **The mouse is parked at an edge, then the user switches to touch.** The strip must come back and catch the next swipe. Test in Task 4; device check C7.
4. **The screen rotates or the scale changes while running.** The strips must move to the new edges. Test in Task 4; device check C10.
5. **A vertical drag starts at the edge, for example on a scrollbar.** It must not count as a swipe. Test in Task 2; device check C4.

---

### Task 1: Toolchain, build skeleton, test harness

**Files:**
- Create: `CMakeLists.txt`, `CMakePresets.json`, `scripts/build.ps1`, `tests/check.h`, `tests/smoke_test.cpp`
- Modify: `.gitignore`

**Interfaces:**
- Produces:
  - `CHECK(...)` in `tests/check.h`. On failure it prints `file(line): CHECK failed: <expression>` to stderr and exits 1.
  - Presets `arm64-debug`, `arm64-release`, `x64-debug` and `x64-release`, each for configure, build and test. Binary dir: `build/<preset>`.
  - `scripts/build.ps1 [-Arch arm64|x64] [-Config Debug|Release] [-NoTest]`: configures, builds and tests; exits non-zero on any failure.

- [x] **Step 1: Check that Smart App Control is off**

Run: `reg query "HKLM\SYSTEM\CurrentControlSet\Control\CI\Policy" /v VerifiedAndReputablePolicyState`
Expected: `0x0`. For any other value, ask the user to turn Smart App Control off: Windows Security > App & browser control > Smart App Control settings > Off. Our unsigned builds, test programs included, won't run until it is off.

- [x] **Step 2: Check that the repo is on the Windows filesystem**

The repo must be under a Windows drive path such as `C:\git\metro11`, not inside WSL's own filesystem; MSVC and CMake can't build from `\\wsl$` paths. If Claude Code runs in WSL, work in the `/mnt/c/...` path and call Windows tools through `powershell.exe -NoProfile -ExecutionPolicy Bypass -File ...`.

- [x] **Step 3: Install the build tools if they are missing**

Run: `& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.ARM64 Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`

If it prints nothing, or `vswhere.exe` doesn't exist, ask the user to approve one UAC prompt, then run:

```
winget install --id Microsoft.VisualStudio.2022.BuildTools --override "--quiet --wait --norestart --add Microsoft.VisualStudio.Workload.VCTools --add Microsoft.VisualStudio.Component.VC.Tools.ARM64 --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 --add Microsoft.VisualStudio.Component.VC.CMake.Project --add Microsoft.VisualStudio.Component.Windows11SDK.26100"
```

Expected: the vswhere command now prints an installation path.

- [x] **Step 4: Write the test harness and the smoke test**

`tests/check.h` (variadic, so commas inside braces work):

```cpp
#pragma once
#include <cstdio>
#include <cstdlib>

#define CHECK(...)                                                        \
    do {                                                                  \
        if (!(__VA_ARGS__)) {                                             \
            std::fprintf(stderr, "%s(%d): CHECK failed: %s\n", __FILE__,  \
                         __LINE__, #__VA_ARGS__);                         \
            std::exit(1);                                                 \
        }                                                                 \
    } while (0)
```

`tests/smoke_test.cpp`:

```cpp
#include "check.h"
int main() { CHECK(1 + 1 == 2); }
```

- [x] **Step 5: Write `CMakeLists.txt`**

- `cmake_minimum_required(VERSION 3.25)`, `project(metro11 LANGUAGES CXX)`.
- C++20, required, no extensions.
- Compile options `/W4 /permissive- /utf-8 /EHsc /Zc:__cplusplus`; definitions `UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX`.
- `enable_testing()`.
- Target `smoke_test` from `tests/smoke_test.cpp`, include dir `tests`, `add_test(NAME smoke_test COMMAND smoke_test)`.

- [x] **Step 6: Write `CMakePresets.json`**

- Version 6.
- A hidden configure preset `base` with generator `Ninja` and binaryDir `${sourceDir}/build/${presetName}`.
- Four configure presets that inherit `base`: `arm64-debug`, `arm64-release`, `x64-debug`, `x64-release`, with `CMAKE_BUILD_TYPE` set to `Debug` or `Release`.
- Build presets and test presets with the same four names. Test presets set `"output": {"outputOnFailure": true}`.

- [x] **Step 7: Write `scripts/build.ps1`**

- Start with `$ErrorActionPreference = 'Stop'`.
- Find Visual Studio with the vswhere command from Step 3.
- Host arch: `$env:PROCESSOR_ARCHITECTURE` maps `ARM64` to `arm64` and `AMD64` to `amd64`. Target arch: `arm64` or `amd64`.
- Enter the developer shell:
  - `Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"`
  - `Enter-VsDevShell -VsInstallPath $vs -SkipAutomaticLocation -DevCmdArguments "-arch=<target> -host_arch=<host>"`
- Preset name: `"$Arch-$($Config.ToLower())"`. Run `cmake --preset`, then `cmake --build --preset`, then `ctest --preset`.
- Skip `ctest` when `-NoTest` is given, or when the target is arm64 and the host is x64 (arm64 tests can't run there). On the 2-in-1, x64 tests run under emulation.
- After each native command: `if ($LASTEXITCODE) { exit $LASTEXITCODE }`.

- [x] **Step 8: Build and test both architectures**

Run: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`, then the same with `-Arch x64`.
Expected, each time: output ends with `100% tests passed, 0 tests failed out of 1`.

- [x] **Step 9: Ignore build output and commit**

Append `build/` to `.gitignore`.

```bash
git add .gitignore CMakeLists.txt CMakePresets.json scripts/build.ps1 tests/check.h tests/smoke_test.cpp
git commit -m "build: add CMake presets, build script and test harness"
```

### Task 2: Edge swipe classifier

**Files:**
- Create: `prototypes/edge-spike/CMakeLists.txt`, `prototypes/edge-spike/swipe.h`, `prototypes/edge-spike/swipe.cpp`, `prototypes/edge-spike/swipe_test.cpp`
- Modify: `CMakeLists.txt` (add `add_subdirectory(prototypes/edge-spike)`)

**Interfaces:**
- Consumes: `CHECK` (Task 1).
- Produces: `swipe.h`. Distances are DIPs measured inward from the edge; times are ms.

```cpp
enum class Edge { Left, Right, Top };
enum class SwipeResult { Tap, Commit, Back, Cancel };

struct SwipeParams {
    float engageDip = 12.0f;      // inward travel before the placeholder shows
    float commitDip = 120.0f;     // release at or beyond this commits
    float flickDipPerMs = 0.5f;   // inward release speed at or above this commits
    float backDip = 24.0f;        // engaged, then released within this of the edge: Back
    uint32_t tapMaxMs = 300;      // never engaged and this short or shorter: Tap
};

class EdgeSwipe {
public:
    explicit EdgeSwipe(SwipeParams p = {});
    void Down(float inwardDip, uint64_t ms);
    void Move(float inwardDip, uint64_t ms);
    SwipeResult Up(float inwardDip, uint64_t ms);
    bool Engaged() const;     // inward travel has reached engageDip at some point
    float MaxInward() const;
};
```

- Also produces the static library target `edge_spike_core`, with public include dir `prototypes/edge-spike`. Later tasks add their sources to it.

- [x] **Step 1: Write the failing test `prototypes/edge-spike/swipe_test.cpp`**

```cpp
#include "check.h"
#include "swipe.h"

int main() {
    {   // a tap at the edge stays a tap
        EdgeSwipe s; s.Down(1, 0);
        CHECK(s.Up(3, 120) == SwipeResult::Tap);
        CHECK(!s.Engaged());
    }
    {   // a slow drag past the commit distance commits
        EdgeSwipe s; s.Down(0, 0); s.Move(50, 100); s.Move(130, 400);
        CHECK(s.Up(130, 500) == SwipeResult::Commit);
    }
    {   // a short fast flick commits
        EdgeSwipe s; s.Down(0, 0); s.Move(20, 10); s.Move(60, 40);
        CHECK(s.Up(70, 50) == SwipeResult::Commit);
    }
    {   // in, then back out to the edge
        EdgeSwipe s; s.Down(0, 0); s.Move(80, 200); s.Move(10, 400);
        CHECK(s.Up(5, 450) == SwipeResult::Back);
        CHECK(s.MaxInward() == 80);
    }
    {   // engaged, then released short and slow: cancel
        EdgeSwipe s; s.Down(0, 0); s.Move(40, 300);
        CHECK(s.Up(40, 600) == SwipeResult::Cancel);
    }
    {   // a drag along the edge (a scrollbar) never engages   [Review Focus 5]
        EdgeSwipe s; s.Down(2, 0); s.Move(3, 150);
        CHECK(s.Up(3, 400) == SwipeResult::Cancel);
        CHECK(!s.Engaged());
    }
}
```

- [x] **Step 2: Add the header, an empty `swipe.cpp` and the targets, then run the test to see it fail**

In `prototypes/edge-spike/CMakeLists.txt`:
- `add_library(edge_spike_core STATIC swipe.cpp)` with public include dir `.`.
- Test target `swipe_test` linking `edge_spike_core`, with include dir `${PROJECT_SOURCE_DIR}/tests`, registered with `add_test`.

Run: `scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved externals for `EdgeSwipe` members.

- [x] **Step 3: Implement `EdgeSwipe` in `swipe.cpp`**

`Up` decides in this order:
1. Never engaged: `Tap` if `upMs - downMs <= tapMaxMs`, otherwise `Cancel`.
2. Inward at `Up` is `<= backDip`: `Back`.
3. Inward at `Up` is `>= commitDip`, or the release speed is `>= flickDipPerMs`: `Commit`.
4. Otherwise: `Cancel`.

Release speed = (inward at `Up` − inward of the oldest sample within the last 50 ms) ÷ the time between those two samples. If that span is 0 ms, use the previous sample instead.

- [x] **Step 4: Run the tests to see them pass**

Run: `scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 2`

- [x] **Step 5: Commit**

```bash
git add CMakeLists.txt prototypes/edge-spike
git commit -m "proto: add edge swipe classifier"
```

### Task 3: Windows edge-swipe settings: off, backup, restore

**Files:**
- Create: `prototypes/edge-spike/edgy.h`, `prototypes/edge-spike/edgy.cpp`, `prototypes/edge-spike/edgy_test.cpp`
- Modify: `prototypes/edge-spike/CMakeLists.txt` (add `edgy.cpp` to `edge_spike_core`, link `advapi32`, add test `edgy_test`)

**Interfaces:**
- Produces: `edgy.h`.

```cpp
inline constexpr wchar_t kWispTouchKey[] = L"Software\\Microsoft\\Wisp\\Touch";   // under HKCU

struct EdgySettings {
    std::optional<uint32_t> left, right;   // Left_Edgy_Enabled, Right_Edgy_Enabled; nullopt = value absent
    bool operator==(const EdgySettings&) const = default;
};

EdgySettings ReadEdgy(const std::wstring& subkey);                    // HKCU\<subkey>
void WriteEdgy(const std::wstring& subkey, const EdgySettings& s);   // nullopt deletes the value
std::string FormatBackup(const EdgySettings& s);                      // "left=0\nright=absent\n"
std::optional<EdgySettings> ParseBackup(const std::string& text);
void TurnOffWindowsSwipes(const std::wstring& subkey, const std::filesystem::path& backup);
bool RestoreWindowsSwipes(const std::wstring& subkey, const std::filesystem::path& backup);
```

- `TurnOffWindowsSwipes` writes the backup file only if it doesn't exist yet, then writes `{0, 0}`.
- `RestoreWindowsSwipes` writes the backup's values back and deletes the file. It returns false if there is no backup file, or the file doesn't parse.

- [x] **Step 1: Write the failing test `prototypes/edge-spike/edgy_test.cpp`**

```cpp
#include "check.h"
#include "edgy.h"
#include <windows.h>

static const std::wstring kTestKey = L"Software\\metro11-test\\Wisp\\Touch";

int main() {
    const auto bk = std::filesystem::temp_directory_path() / "metro11-edgy-test.txt";
    auto clean = [&] {
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\metro11-test");
        std::filesystem::remove(bk);
    };
    clean();

    // backup text round trip
    CHECK(FormatBackup({0u, std::nullopt}) == "left=0\nright=absent\n");
    CHECK(ParseBackup("left=0\nright=absent\n") == EdgySettings{0u, std::nullopt});
    CHECK(!ParseBackup("nonsense").has_value());

    // turn off, then restore the original values   [Review Focus 2: --restore uses this path]
    WriteEdgy(kTestKey, {1u, std::nullopt});
    TurnOffWindowsSwipes(kTestKey, bk);
    CHECK(ReadEdgy(kTestKey) == EdgySettings{0u, 0u});
    CHECK(RestoreWindowsSwipes(kTestKey, bk));
    CHECK(ReadEdgy(kTestKey) == EdgySettings{1u, std::nullopt});
    CHECK(!std::filesystem::exists(bk));

    // a second turn-off (second instance) keeps the first backup   [Review Focus 1]
    WriteEdgy(kTestKey, {1u, 1u});
    TurnOffWindowsSwipes(kTestKey, bk);
    TurnOffWindowsSwipes(kTestKey, bk);
    CHECK(RestoreWindowsSwipes(kTestKey, bk));
    CHECK(ReadEdgy(kTestKey) == EdgySettings{1u, 1u});

    // restore without a backup changes nothing
    WriteEdgy(kTestKey, {0u, 0u});
    CHECK(!RestoreWindowsSwipes(kTestKey, bk));
    CHECK(ReadEdgy(kTestKey) == EdgySettings{0u, 0u});

    clean();
}
```

- [x] **Step 2: Add the header, an empty `edgy.cpp` and the test target, then run the test to see it fail**

Run: `scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved externals for the `edgy.h` functions.

- [x] **Step 3: Implement `edgy.cpp`**

- Read with `RegGetValueW` (`RRF_RT_REG_DWORD`). A missing value or key gives `nullopt`.
- Write with `RegSetKeyValueW` (`REG_DWORD`); this creates the key if needed. Delete with `RegDeleteKeyValueW`.
- Backup: create the parent folder with `std::filesystem::create_directories`.

- [x] **Step 4: Run the tests to see them pass**

Run: `scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 3`

- [x] **Step 5: Commit**

```bash
git add prototypes/edge-spike
git commit -m "proto: turn Windows edge swipes off and restore them from a backup"
```

Whether Windows applies these values without a sign-out is unknown. Task 6 finds out.

### Task 4: Strip windows, mouse pass-through, logging

**Files:**
- Create: `prototypes/edge-spike/strip_geometry.h`, `prototypes/edge-spike/strip_geometry.cpp`, `prototypes/edge-spike/strip_geometry_test.cpp`, `prototypes/edge-spike/main.cpp`
- Modify: `prototypes/edge-spike/CMakeLists.txt`:
  - Add `strip_geometry.cpp` to `edge_spike_core`.
  - Add the test `strip_geometry_test`.
  - Add the executable `edge-spike` from `main.cpp`, linking `edge_spike_core user32 shcore`.

**Interfaces:**
- Consumes: `Edge`, `EdgeSwipe`, `SwipeResult` (Task 2); `kWispTouchKey`, `TurnOffWindowsSwipes`, `RestoreWindowsSwipes` (Task 3).
- Produces: `strip_geometry.h`. Units are physical pixels unless a name ends in `Dip`.

```cpp
// Strip for one edge of a monitor; width = max(1, lround(widthDip * dpi / 96)).
// The top strip spans between the two side strips.
RECT StripRect(Edge e, const RECT& monitor, UINT dpi, float widthDip);
// Inward distance of p from the edge, in DIPs: float(pixel distance) * 96.0f / float(dpi).
float InwardDip(Edge e, const RECT& monitor, UINT dpi, POINT p);
// True once the cursor is more than marginDip from the strip: Chebyshev distance
// to the strip's nearest pixel (0 inside), converted to DIPs like InwardDip.
bool StripShouldReturn(const RECT& strip, UINT dpi, float marginDip, POINT cursor);
```

- Produces: the `edge-spike.exe` command line.

| Option | Default | Meaning |
| --- | --- | --- |
| `--width <dip>` | 4 | Strip width |
| `--seconds <n>` | 1800 | Exit automatically after this long |
| `--show-strips` | off | Draw the strips red at alpha 96 instead of invisible |
| `--keep-windows-swipes` | off | Leave Windows' own swipes alone |
| `--restore` | off | Restore Windows' swipes from the backup, then exit |

- Produces two files:
  - Backup: `%LOCALAPPDATA%\metro11\edge-spike-backup.txt`.
  - Log: `%LOCALAPPDATA%\metro11\edge-spike.log`, also echoed to stdout.
- Log lines have the form `<msSinceStart>,<kind>,...`. The kinds:
  - `strips,<count>,<widthDip>,<dpi>,<left>,<top>,<right>,<bottom>`: the monitor rect; written at start and after every reposition.
  - `edgy,off|restored|kept`
  - `gesture,<left|right|top>,<downDip>,<maxDip>,<upDip>,<durationMs>,<tap|commit|back|cancel>,<meanLatencyMs>`
  - `passthrough,<left|right|top>,on|off`
  - `click-on-strip,<left|right|top>,mouse|pen`
  - `exit`

- [x] **Step 1: Write the failing test `prototypes/edge-spike/strip_geometry_test.cpp`**

```cpp
#include "check.h"
#include "strip_geometry.h"

static bool Same(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

int main() {
    const RECT land{0, 0, 1920, 1280};   // 150% scale = 144 dpi
    CHECK(Same(StripRect(Edge::Left, land, 144, 4.0f), RECT{0, 0, 6, 1280}));
    CHECK(Same(StripRect(Edge::Right, land, 144, 4.0f), RECT{1914, 0, 1920, 1280}));
    CHECK(Same(StripRect(Edge::Top, land, 144, 4.0f), RECT{6, 0, 1914, 6}));
    // rotated to portrait   [Review Focus 4]
    CHECK(Same(StripRect(Edge::Right, RECT{0, 0, 1280, 1920}, 144, 4.0f), RECT{1274, 0, 1280, 1920}));
    // never thinner than 1 px
    CHECK(Same(StripRect(Edge::Left, RECT{0, 0, 800, 600}, 96, 0.2f), RECT{0, 0, 1, 600}));

    CHECK(InwardDip(Edge::Right, land, 144, POINT{1890, 500}) == 20.0f);
    CHECK(InwardDip(Edge::Top, land, 144, POINT{100, 15}) == 10.0f);

    // a parked cursor keeps the strip click-through; moving away brings it back   [Review Focus 3]
    const RECT right{1914, 0, 1920, 1280};
    CHECK(!StripShouldReturn(right, 144, 16.0f, POINT{1900, 10}));
    CHECK(StripShouldReturn(right, 144, 16.0f, POINT{1880, 10}));
}
```

- [x] **Step 2: Add the header, an empty `strip_geometry.cpp` and the test target, then run the test to see it fail**

Run: `scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved externals for `StripRect`, `InwardDip`, `StripShouldReturn`.

- [x] **Step 3: Implement `strip_geometry.cpp`, then run the tests to see them pass**

Run: `scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 4`

- [x] **Step 4: Write `main.cpp`**

Startup and exit:
- **Single instance:** a named mutex `Local\metro11-edge-spike`. If it already exists, print `already running` and exit with code 1.
- **DPI:** call `SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)` before anything else.
- **Windows' swipes:** unless `--keep-windows-swipes`, call `TurnOffWindowsSwipes(kWispTouchKey, backup)` and log `edgy,off`.
- **Restore on every exit path:** the end of the message loop, a console control handler (all events), and `WM_ENDSESSION`. Calling `RestoreWindowsSwipes` twice is safe.
- **`--restore`:** call `RestoreWindowsSwipes`, log the result, and exit. Do this before taking the single-instance mutex.

Strip windows:
- One strip per edge, on the primary monitor: `MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY)`, its `rcMonitor`, and `GetDpiForMonitor` with `MDT_EFFECTIVE_DPI`.
- Window style: `WS_POPUP`. Extended style: `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED`.
- Call `SetLayeredWindowAttributes` with alpha 1. Alpha 0 would let touch through as well.

Pointer messages:
- `WM_POINTERDOWN` with `PT_TOUCH`, while no gesture is active: remember the pointer id and call `EdgeSwipe::Down(InwardDip(...), POINTER_INFO::dwTime)`. Ignore other pointer ids until that gesture ends.
- `WM_POINTERDOWN` with `PT_PEN` or `PT_MOUSE`: log `click-on-strip`.
- `WM_POINTERUPDATE` for the active id: call `Move`. Take a latency sample: QPC now minus `POINTER_INFO::PerformanceCount`, in ms, when that count is non-zero.
- `WM_POINTERUPDATE` from a hovering pen (`!IS_POINTER_INCONTACT_WPARAM`): turn pass-through on.
- `WM_POINTERUP` or `WM_POINTERCAPTURECHANGED` for the active id: call `Up` and log the `gesture` line.
- Return 0 for all pointer messages, so Windows doesn't turn them into mouse input.

Mouse and touchpad:
- Don't call `EnableMouseInPointer`.
- `WM_MOUSEMOVE`: turn pass-through on.
- `WM_LBUTTONDOWN` or `WM_RBUTTONDOWN`: log `click-on-strip,<edge>,mouse`.

Pass-through:
- On: add `WS_EX_TRANSPARENT` to the strip and log it.
- A 50 ms timer calls `GetCursorPos`. When `StripShouldReturn(strip, dpi, 16.0f, cursor)` is true, remove `WS_EX_TRANSPARENT` and log it.

Keeping the strips in place:
- `SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, ..., WINEVENT_OUTOFCONTEXT)`: on each event, put every strip back at `HWND_TOPMOST` (`SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE`).
- `WM_DISPLAYCHANGE` or `WM_DPICHANGED`: recompute the monitor rect and DPI, reposition the strips, and log `strips`.

Quitting:
- `WM_CLOSE` on any strip quits.
- The `--seconds` timer quits.

- [x] **Step 5: Build and self-check without touching the screen**

1. Run `scripts/build.ps1 -Arch arm64`.
2. Run `reg query HKCU\Software\Microsoft\Wisp\Touch` and note the result; this is the baseline.
3. Start `build\arm64-debug\prototypes\edge-spike\edge-spike.exe --seconds 15 --show-strips` in the background.
4. While it runs:
   - `reg query` shows `Left_Edgy_Enabled` and `Right_Edgy_Enabled` at `0x0`.
   - Starting a second copy prints `already running`.
5. After it exits:
   - `reg query` matches the baseline (absent values are absent again).
   - The log contains a `strips,3,...` line and ends with `edgy,restored` and then `exit`.

- [x] **Step 6: Commit**

```bash
git add prototypes/edge-spike
git commit -m "proto: add edge strips with mouse pass-through and logging"
```

### Task 5: Composition placeholder that follows the finger

**Files:**
- Create: `prototypes/edge-spike/pose.h`, `prototypes/edge-spike/pose.cpp`, `prototypes/edge-spike/pose_test.cpp`, `prototypes/edge-spike/overlay.h`, `prototypes/edge-spike/overlay.cpp`
- Modify:
  - `prototypes/edge-spike/main.cpp`
  - `prototypes/edge-spike/CMakeLists.txt`:
    - `pose.cpp` goes into `edge_spike_core`, and `pose_test` is added.
    - `overlay.cpp` goes into `edge-spike`, which also links `windowsapp` and `CoreMessaging`.

**Interfaces:**
- Consumes: `Edge`, `EdgeSwipe::Engaged()` (Task 2); the pointer handling in `main.cpp` (Task 4).
- Produces:

```cpp
// pose.h: monitor-relative DIPs
struct CardPose {
    float x, y, w, h;
    bool operator==(const CardPose&) const = default;
};
inline constexpr float kBarWidthDip = 86.0f;   // placeholder; Plan 3 measures the real charms bar
// Right: bar kBarWidthDip wide, full height, x = max(monW - kBarWidthDip, fingerX).
// Left: card monW * 2 / 5 by monH * 2 / 5, vertically centred, right edge at fingerX.
// Top: the same card size, centred on the finger.
CardPose PoseFor(Edge e, float fingerXDip, float fingerYDip, float monWDip, float monHDip);

// overlay.h: needs a DispatcherQueue on the calling thread (created in main)
class Overlay {
public:
    Overlay();
    void Begin(Edge e, const RECT& monitor, UINT dpi);   // place on the monitor, show without activating
    void Track(float fingerXDip, float fingerYDip);      // monitor-relative DIPs; sets the visual directly
    void End(bool commit);                               // animate to rest, then hide
};
```

- [x] **Step 1: Write the failing test `prototypes/edge-spike/pose_test.cpp`**

```cpp
#include "check.h"
#include "pose.h"

int main() {
    // right: charms-style bar, never further in than fully open
    CHECK(PoseFor(Edge::Right, 1800, 500, 1920, 1280) == CardPose{1834, 0, 86, 1280});
    CHECK(PoseFor(Edge::Right, 1900, 500, 1920, 1280) == CardPose{1900, 0, 86, 1280});
    // left: card vertically centred, right edge at the finger
    CHECK(PoseFor(Edge::Left, 300, 500, 1920, 1280) == CardPose{-468, 384, 768, 512});
    // top: card centred on the finger
    CHECK(PoseFor(Edge::Top, 960, 400, 1920, 1280) == CardPose{576, 144, 768, 512});
}
```

- [x] **Step 2: Add the header, an empty `pose.cpp` and the test target, then run the test to see it fail**

Run: `scripts/build.ps1 -Arch arm64`
Expected: FAIL with `LNK2019` unresolved external `PoseFor`.

- [x] **Step 3: Implement `PoseFor`, then run the tests to see them pass**

Run: `scripts/build.ps1 -Arch arm64`
Expected: `100% tests passed, 0 tests failed out of 5`

- [x] **Step 4: Implement `Overlay` and wire it into `main.cpp`**

Setup, in `main`, before creating the `Overlay`:
1. `winrt::init_apartment(winrt::apartment_type::single_threaded)`
2. `CreateDispatcherQueueController` with `DQTYPE_THREAD_CURRENT` and `DQTAT_COM_STA`.

The overlay window:
- Style `WS_POPUP`. Extended style `WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`.
- Hidden until `Begin`.

The visuals:
- A `Compositor`, and a target from `ICompositorDesktopInterop::CreateDesktopWindowTarget(hwnd, TRUE, ...)`.
- A root `ContainerVisual` scaled by dpi/96, so its children use DIPs.
- One `SpriteVisual` with a colour brush: black for Right, `#2B579A` for Left and Top.

`Begin`: `SetWindowPos(HWND_TOPMOST, <monitor rect>, SWP_SHOWWINDOW | SWP_NOACTIVATE)`.

`End`:
- Animate `Offset` with a `Vector3KeyFrameAnimation` and `Size` with a `Vector2KeyFrameAnimation`.
- Both take 367 ms and use `CreateCubicBezierEasingFunction({0.1f, 0.9f}, {0.2f, 1.0f})`.
- Run them inside a `CompositionScopedBatch`; when the batch completes, hide the window.
- Resting pose after a commit: for Right, the bar fully in (x = monW − 86); for Left and Top, the card fills the monitor.
- Resting pose otherwise: the visual slides back off its own edge.

Wiring in `main.cpp`:
- The first time `Engaged()` is true: call `Begin`.
- On each move while engaged: call `Track`.
- On up: call `End(result == SwipeResult::Commit)`.

- [x] **Step 5: Build and smoke-check with the user**

Run `scripts/build.ps1 -Arch arm64`, then start `edge-spike.exe --seconds 120`. Ask the user to swipe in once each from the left, right and top edges.
Expected: a placeholder follows the finger and settles smoothly on release, and the log has three `gesture` lines.

- [x] **Step 6: Commit**

```bash
git add prototypes/edge-spike
git commit -m "proto: add composition placeholder that follows the finger"
```

### Task 6: Device session, findings and go/no-go

**Files:**
- Create: `docs/prototypes/edge-spike-findings.md`

**Interfaces:**
- Consumes: the `edge-spike.exe` command line and the log format (Task 4).
- Produces: the findings that Plans 2 and 3 build on: the strip width, the swipe thresholds, the result of each check, and the user's go/no-go decision.

- [x] **Step 1: Prepare the session**

Ask the user for about 30 minutes with the 2-in-1, and to open these windows:
- Edge, maximized on a long page, opened after another page so it has history to go back to.
- Notepad, maximized on a long saved text file, so it has a vertical scrollbar.
- System Information (`msinfo32`), maximized, showing Software Environment > System Drivers. It has a classic scrollbar at the right screen edge.
- File Explorer.
- Terminal, run as administrator.
- The Settings app.

Record the Windows version from `reg query "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion" /v DisplayVersion` and `/v CurrentBuild`.

- [x] **Step 2: Baseline, with the prototype not running**

Ask the user to swipe in from the left edge and from the right edge.
Expected: Widgets and Notification Center open. Record the result.

- [x] **Step 3: Measure how thin the strips can be**

1. Run `edge-spike.exe --width 24 --show-strips`.
2. Ask the user for 10 slow and 10 fast swipes from each edge, each starting on the bezel. Quit with Ctrl+C.
3. From the `gesture` lines, collect `downDip` per edge.
4. W is the smallest whole DIP that is above 95% of those values, with a minimum of 2.
5. If W is more than 8, stop and ask the user. A strip that wide covers too much of a scrollbar; the spec says "well under a scrollbar's width".

- [x] **Step 4: Run the checks with `edge-spike.exe --width W`**

For each check, record the result and the matching log lines.

| # | Ask the user to… | Passes when |
| --- | --- | --- |
| C1 | Swipe in from the left, right and top edges | Our placeholder appears. Widgets and Notification Center don't open. |
| C2 | In maximized Edge: swipe in from the left, then the top, then the right edge | Edge doesn't go back a page, its tabs don't move, and the page doesn't scroll. |
| C3 | Swipe slowly and quickly from each edge | The placeholder tracks the finger with no visible lag and settles smoothly. Record the user's rating (none, slight, or visible lag) and the mean `meanLatencyMs`. |
| C4 | In System Information, by touch: drag the scrollbar thumb, touching it in the middle of its width | The scrollbar works, and no swipe is logged. Modern apps such as Notepad and Edge often don't let touch drag their scrollbars at all; that isn't a failure of ours. |
| C5 | With the touchpad: click the top-right corner pixel of maximized Notepad (its close button), click an Edge tab on the top pixel row, and drag Notepad's scrollbar on the rightmost pixel column | All three work, and the log has no `click-on-strip`. |
| C6 | Repeat C5 with a pen, if the user has one | Same as C5. |
| C7 | Park the touchpad cursor at the right edge, then swipe in from the right edge by touch | The placeholder appears, and the log shows `passthrough,right,off` before the gesture. |
| C8 | Repeat C1 over the maximized admin Terminal | The placeholder appears, and Terminal gets no input. |
| C9 | Repeat C1 over Edge in full screen (F11), a full-screen video in Edge, and the Settings app | The placeholder appears, and Windows' small edge "tab" doesn't show. |
| C10 | Rotate the 2-in-1 to portrait and back, swiping after each turn | The log shows a new `strips` line each time, and swipes work on the new edges. |
| C11 | Quit with Ctrl+C, then swipe in from the left and right edges | The log ends with `edgy,restored` and `exit`. Widgets and Notification Center open again without signing out. |
| C12 | Start it again, run `taskkill /f /im edge-spike.exe`, then `edge-spike.exe --restore`, then swipe in from the left and right | Windows' panels open again. |

- [x] **Step 5: If C1 fails (Windows' own panel still opens), investigate**

1. Confirm with `reg query` that both values are `0x0`.
2. Install Sysinternals Process Monitor (`winget search "Process Monitor"` finds it; it needs one UAC prompt). Filter on `SystemSettings.exe`, then ask the user to flip the two edge switches in Settings > Bluetooth & devices > Touch.
3. Record every registry write and other operation it makes besides the two values. Try those in `edgy.cpp`.
4. If only signing out applies the change, record that and ask the user how to proceed before Plan 2.

- [x] **Step 6: If C2 fails, retry wider, then stop if it still fails**

Retry C2 with W + 4, staying at 8 or below. If it still fails, stop. Write the findings and take the options to the user.

- [x] **Step 7: Write `docs/prototypes/edge-spike-findings.md`**

Sections:
- **Windows version.**
- **Baseline.**
- **Windows' swipe switches:** do they apply live? Include anything Step 5 found.
- **Strip width W:** the `downDip` minimum, median and 95th percentile per edge.
- **Thresholds:** the `SwipeParams` used, and whether the user felt them right.
- **Checks C1–C12:** a table with pass or fail and notes.
- **Latency.**
- **Problems and proposed fixes.** For example, if `click-on-strip` shows up, re-send the click with `SendInput` after making the strip click-through.
- **Recommendation for Plans 2 and 3.**
- **The user's decision.**

- [x] **Step 8: Commit and ask the user to decide**

```bash
git add docs/prototypes/edge-spike-findings.md
git commit -m "docs: record edge prototype findings"
```

Ask the user: go ahead with Plan 2, using W and these thresholds? Or, if a check failed, change the design? Record the answer in the findings.

---

## After this plan

Plans 2–6 are written after this plan's findings, from the same spec, on the 2-in-1. The planned order:

- **Plan 2, app core:**
  - Single instance, settings files, and mode on/off with backup and restore of Windows settings (taskbar auto-hide, edge swipes).
  - Tray menu, autostart, and a watchdog that stops after a crash loop.
  - Forced maximize with exclusions.
  - CI on GitHub Actions (arm64 and x64).
- **Plan 3, edge input, charms and motion foundation:**
  - The real edge input, built from these findings; hot corners; shortcuts.
  - Composition plus Direct2D/DirectWrite drawing, and the motion constants.
  - Charms bar, clock box, Settings pane, power menu, Personalize and About.
  - Deletes `prototypes/edge-spike/`.
- **Plan 4, Start:**
  - The app list, icons and tile colours, and the layout file.
  - Start screen, All Apps, customizing, zoom-out, and launch-or-switch.
  - The Windhawk mod, and sign-in landing on Start.
- **Plan 5:** the switcher and top-edge snap.
- **Plan 5b:** without the taskbar: five charms, the programs' icons beside the clock box, the Win key, and an option that hides the taskbar (spec 9.2). It takes the place of the Start redirect mod.
- **Plan 5c:** Start's tiles show their apps' notifications (spec 9.5).
- **Plan 6, ship:**
  - The admin helper, packaging and first run, uninstall, the README, and the release workflow.
  - A motion pass against the Windows 8.1 references.
