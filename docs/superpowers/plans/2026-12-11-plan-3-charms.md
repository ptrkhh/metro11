# metro11 Plan 3: Edge Input, Charms and the Motion Foundation

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** While Windows 8 mode is on, the charms work as in Windows 8.1:
- A right-edge touch swipe pulls in the charms bar under the finger, with the clock box.
- The right corners show the charms hint for the mouse, touchpad and pen.
- Win+C opens the bar; Win+I opens the Settings pane.
- The Search and Start charms open Windows' own Search and Start (ours comes in Plan 4).
- The Settings charm opens our pane:
  - Exit Windows 8 mode and About.
  - Six quick buttons with their current values.
  - A Power menu with Sleep, Shut down and Restart.

**Architecture:** The app's UI thread gets a DispatcherQueue and a Windows.UI.Composition compositor.
- Every piece of our UI (bar, clock box, pane, menu) is a small topmost window of its own, showing composition visuals. Their text and icons are drawn with Direct2D and DirectWrite into composition surfaces. Animations run on the system compositor with the WinJS values.
- Input comes from three places:
  - Thin click-through-for-mouse strips along the right edge of touch displays.
  - A 20 Hz cursor poll for the corners.
  - A low-level keyboard hook on a thread of its own for Win+C and Win+I.
- Pure logic lives in `metro11_core` with CTest tests: the swipe recognizer, strip geometry, the hot-corner model and the charm layout.

**Tech Stack:** C++20, MSVC, CMake presets and `scripts/build.ps1` (Plan 1), CTest with `tests/check.h`, C++/WinRT, Windows.UI.Composition (`DesktopWindowTarget`, `CompositionDrawingSurface`), Direct3D 11, Direct2D 1.1, DirectWrite, Win32 pointer input, Raw Input, `SetWindowsHookEx(WH_KEYBOARD_LL)`, Core Audio (`IAudioEndpointVolume`), `Windows.Networking.Connectivity`, `InitiateShutdown`.

**Spec:** `docs/superpowers/specs/2026-12-05-metro11-design.md`, sections 9.3, 9.4, 10, 11, 12 and 13. Plan 1's findings: `docs/prototypes/edge-spike-findings.md`. Plan 2 built the app this extends: `docs/superpowers/plans/2026-12-05-plan-2-app-core.md`.

**Where this runs:** on the user's ARM64 2-in-1, with Claude Code running there.
- Steps that say "Ask the user" need the user's fingers, mouse or eyes.
- Running `metro11.exe` turns Windows 8 mode on: taskbar auto-hide on, Windows' edge swipes off. Tell the user before each run. Every device step ends with Windows' own settings back (tray > Quit).
- Implementer subagents never start `metro11.exe` and never run `system_check.exe --flip`. The controller runs device steps with the user.

## Decisions made before this plan

The user, 2026-12-11:
- **Personalize** (Start colours and background) moves to Plan 4, with Start, where its effect can be seen [U].
- **The Keyboard quick button** sends Win+Space: Windows' own switcher, which switches to the next keyboard at once [U]. Windows 11 can't show its list without switching.
- **A tap outside the bar or pane** closes it and also reaches what was tapped [U]. So the bar and panes are windows only as big as they look; a hung app never leaves a screen-wide layer behind.

Probes on the 2-in-1, 2026-12-11:
- **Sleep.** This PC has only Modern Standby (`powercfg /a`: no S3).
  - Posting `WM_SYSCOMMAND`/`SC_MONITORPOWER` with 2 made Windows log Kernel-Power 506, "The system is entering Modern Standby, Reason: SC_MONITORPOWER".
  - In the same second, Windows locked the session: "console locked" from the audio service, "Lock Session" from the fingerprint driver.
  - So turning the display off is Windows' own Sleep here.
- **Windows' panels:**
  - `ms-actioncenter:` opens Notification Center.
  - `ms-availablenetworks:` opens Quick Settings at the Wi-Fi list.
  - `ms-actioncenter:controlcenter/...` did nothing, so Quick Settings is Win+A.
- **Wi-Fi name.** `ConnectionProfile.WlanConnectionProfileDetails().GetConnectedSsid()` returns it without location permission. (WlanAPI's SSID calls need location permission since 24H2.)
- **Keyboards.** The user has one keyboard (`en-US`).

Calls of this plan's own (each a [C] for the user to check):
- **Win+Q is left to Windows.** Its own meaning, Windows Search, is already ours.
- **The Start charm opens Windows' own Start** (an injected Win key) until our Start lands in Plan 4.
- **The left edge, the top edge, the left corners and the Win key** belong to Plans 4 and 5; this plan builds only the right edge and the right corners.
- **The prototype is deleted here**, as Plan 1 said. Its Raw Input contact parsing for the top edge, which Plan 5 needs, stays in git: `git show ed124f4:prototypes/edge-spike/main.cpp`, function `OnRawInput`.
- **Recorded-trace tests** (spec section 14) come with Plan 5's switcher gestures. The charms swipe keeps Plan 1's recognizer and its tests, which the user tried and kept on the device.
- **No live-updating values.** The clock box and the quick buttons show what was true when they opened.

## Global Constraints

- Windows 11 24H2 and newer; ARM64 and x64 builds.
- Runs as a normal user, never elevated. No `uiAccess`, nothing injected into other processes, no network. One instance. Per-monitor DPI aware (v2).
- "Edge swipes are touch only. Pen and mouse use the corners [C]."
- "Mouse pass-through [C]: an edge strip must never take a mouse, touchpad or pen click." The strip turns click-through when the mouse enters it and comes back when the mouse leaves or touch is used (any Raw Input contact). "The touch that brings a strip back still goes to the app underneath; the next one is ours."
- Right strip width 6 DIP [U]. "Edge strips exist only on touch displays [C]." "Edges stay active over full-screen apps, as in Windows 8 [C]."
- A strip exists only while Windows' own swipe on that edge is off, so the two never fight.
- Corners: "Top-right or bottom-right: charms hint; the bar turns solid when the mouse slides along the edge." "Until the tip shows, a corner never blocks a click on the app beneath [C]."
- Keyboard: "Win+C: charms. ... Win+I: Settings charm. Win+Q: Search." "These replace Windows 11's meanings only while the mode is on." "Known limit [C]: while an elevated app has focus, an unelevated app can't see these keys."
- Charms (spec 9.4):
  - "Bar: solid black, full height, at the right edge. Search, Start, Settings, with Start in the middle."
  - "Clock box: shows bottom-left while the bar is open: time, date, Wi-Fi and battery."
  - "Search charm: opens Windows Search (Win+S) [U]."
  - "Settings charm: opens our pane. Title 'Settings', subtitle 'Windows 8 mode'."
  - Six quick buttons "each with its current value under the icon": Wi-Fi, Volume, Screen, Notifications, Power, Keyboard. "'Change PC settings': opens the Settings app [P]."
  - "Shut down and Restart must install pending Windows updates, as Windows' own do (for example `InitiateShutdown` with `SHUTDOWN_INSTALL_UPDATES`) [C]."
  - "Close a pane or the bar: tap outside it, swipe it back to the right, or press Esc."
  - "Every charm and quick-button action goes through one dispatch point, so own panes can replace Windows' panels later [U]."
- Look: "flat solid colours, square corners, Segoe UI (Light for large text), a solid black charms bar and clock box" [U]. Mockups: `docs/superpowers/specs/2026-12-05-metro11-mockups/charms.html` and `visual-style.html` (option A).
- Motion, from WinJS `Animations.js`: main easing curve `cubic-bezier(0.1, 0.9, 0.2, 1)`; panels in and out 364 px, 550 ms; edge UI in and out 70 px, 367 ms; popups in: opacity 83 ms, 50 px, 367 ms; press 0.975, 167 ms; fade in 250 ms, fade out 167 ms. "WinJS pixel values are effective pixels at 100% scale." "Animations run on the system compositor."
- Targets: "No dropped frames at the display's refresh rate on the 2-in-1." "Anything that follows a finger is at most one frame behind the latest touch position."
- Multi-monitor: charms "open on the monitor where they were invoked: the corner's or edge's monitor, or for shortcuts, the foreground window's monitor."
- Failure even if it works: "A full-screen overlay of ours that stays up when our app hangs." "Taking mouse, touchpad or pen clicks at screen edges: scrollbars at the right edge, browser tabs at the top, the close button in the top-right corner."
- Technology: "Windows.UI.Composition for the visual tree and animations", "Direct2D and DirectWrite, drawn into composition surfaces", "No XAML and no WinUI 3".
- Not in this plan: the left edge and switcher, the top edge, the left corners, the Win key and Win+Tab (Plans 4–5); Personalize (Plan 4); mod status, admin helper and Uninstall in About (Plans 4, 6); the motion pass against Windows 8.1 references (Plan 6).

## Review Focus

1. **An edge strip never takes a mouse, touchpad or pen click.**
   - It turns click-through for the mouse and a hovering pen, and comes back on touch.
   - A scrollbar at the right edge stays draggable by mouse, and by touch beyond the 6 DIP strip.
   - Test in Task 3; device checks in Task 7.
2. **Nothing of ours covers the screen.** The bar, clock box, pane and menu are windows only as big as they look. If the app hangs, the rest of the screen keeps working until the watchdog restarts it. Tasks 6, 9, 10; checklist in Task 11.
3. **The keyboard hook never slows anyone's typing**, and takes only Win+C and Win+I, only while the mode is on.
   - It runs on its own thread and ignores injected keys.
   - It masks the Win release, so Start doesn't open.
   - It leaves Ctrl, Alt and Shift combinations alone.
   - Task 5.
4. **Every way the charms open has ways to close.**
   - Esc, a tap or click outside, a swipe back to the right, and Win+C again.
   - The mouse leaving a mouse-opened bar.
   - Mode exit, and a display change.
   - An old close animation never hides a newer opening.
   - Tasks 6–10.
5. **A corner never blocks a click before the hint shows**, and the hint itself never covers the corner pixels. Tests in Task 4; device checks in Task 8.
6. **After sleep, a GPU reset or a display change, our UI still draws.** A lost device is replaced on the next draw; every opening redraws. Task 6; checklist in Task 11.

## File Structure

```
src/core/                        metro11_core: pure logic, CTest tests beside it
  edge_swipe.h/.cpp (+_test)     the touch swipe recognizer (moved from the prototype)
  edge_geometry.h/.cpp (+_test)  strip rectangles, inward distances, when a click-through strip comes back
  hot_corner.h/.cpp (+_test)     the right corners for mouse, touchpad and pen
  charms_layout.h/.cpp (+_test)  where the three charms sit on the bar
src/app/                         metro11.exe
  keys.h/.cpp                    Win+C and Win+I: a low-level keyboard hook on its own thread
  ui.h/.cpp                      composition, Direct2D/DirectWrite, layers, sprites, text, motion, foreground
  motion.h                       the WinJS motion values
  look.h                         Windows 8.1 sizes, colours, fonts and glyphs
  status.h/.cpp                  time, date, network, battery, volume, keyboard language
  actions.h/.cpp                 the one dispatch point for charm and quick-button actions
  charms.h/.cpp                  the charms bar and the clock box
  edges.h/.cpp                   right-edge strips on touch displays
  corners.h/.cpp                 the right hot corners
  pane.h/.cpp                    the Settings pane, About, and the Power menu
  power.h/.cpp                   Sleep, Shut down, Restart
```

Deleted: `prototypes/edge-spike/` (Task 3) and `tests/smoke_test.cpp` (Task 1).

The build and test command, in every task:
- Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`.
- From WSL, run `powershell.exe` the same way from `/mnt/d/git/metro11`, piping through `tr -d '\r'`.
- It must end with `100% tests passed` and print no `warning C`.

If MSVC rejects an API detail in this plan's code, fix it the smallest way that keeps the behaviour, and say so in the report.

---
### Task 1: Build and CI upkeep

**Files:**
- Delete: `tests/smoke_test.cpp`
- Modify: `CMakeLists.txt`, `.github/workflows/build.yml`

**Interfaces:**
- Consumes: nothing.
- Produces: nothing new. CTest runs 10 tests from here on: the smoke test goes; the real tests made it redundant, and its `CHECK(1 + 1 == 2)` raised warning C4127.

- [ ] **Step 1: Remove the smoke test**

Delete `tests/smoke_test.cpp`, and remove these three lines from `CMakeLists.txt` (keep `enable_testing()`; `tests/check.h` stays):

```cmake
add_executable(smoke_test tests/smoke_test.cpp)
target_include_directories(smoke_test PRIVATE tests)
add_test(NAME smoke_test COMMAND smoke_test)
```

- [ ] **Step 2: Tighten CI**

Replace `.github/workflows/build.yml` with:

```yaml
name: build

on:
  push:
  pull_request:

permissions:
  contents: read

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
    timeout-minutes: 30
    steps:
      - uses: actions/checkout@v5
      - name: Build and test (Release)
        run: powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch ${{ matrix.arch }} -Config Release
```

- [ ] **Step 3: Build and test**

Run the build and test command.
Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.

CI itself is checked when the controller pushes at the end of the plan (with the user's OK).

- [ ] **Step 4: Commit**

```bash
git add -A CMakeLists.txt tests .github/workflows/build.yml
git commit -m "build: drop the smoke test, tighten CI permissions and timeouts"
```

---

### Task 2: One mode switch, and Plan 2's parked fixes

**Files:**
- Modify: `src/core/settings.h`, `src/core/settings.cpp`, `src/core/settings_test.cpp`
- Modify: `src/app/app.h`, `src/app/app.cpp`, `src/app/watchdog.cpp`, `src/core/system.cpp`

**Interfaces:**
- Consumes: `LoadSettings`, `SaveSettings`, `EnterMode`, `ExitMode` (Plan 2).
- Produces:
  - `LoadedSettings::unreadable`: the file exists but couldn't be read.
  - `void SetMode(bool on)` in `app.h`. It turns the mode on or off and saves the choice. The tray menu uses it now; the Settings pane's "Exit Windows 8 mode" uses it in Task 9.

Plan 2's final review parked these for this plan:
- The tray toggle overwrote a `settings.json` that couldn't be read.
- Explorer restarts re-applied auto-hide after a failed EnterMode.
- A second tray click while the menu was open nested menus.
- The watchdog logged a stale error code, said nothing at sign-out, and never noticed an app that hung before making its window.
- The edge-swipe layout check said nothing when it refused.

- [ ] **Step 1: Write the failing test**

In `src/core/settings_test.cpp`:
- After `CHECK(!first.existed && first.settings == Settings{});` add `CHECK(!first.unreadable);`.
- After `CHECK(again.existed && again.settings == custom);` add `CHECK(!again.unreadable);`.
- After `CHECK(broken.existed && broken.settings == Settings{});` add `CHECK(!broken.unreadable);`.
- Replace `CHECK(locked.existed && locked.settings == Settings{});` with `CHECK(locked.existed && locked.unreadable && locked.settings == Settings{});`.

Run the build and test command.
Expected: a compile error in `settings_test.cpp`: `unreadable` is not a member of `LoadedSettings`.

- [ ] **Step 2: Add the field**

In `src/core/settings.h`, replace `struct LoadedSettings` and the comment above `LoadSettings` with:

```cpp
struct LoadedSettings {
    Settings settings;
    bool existed = false;      // false on the first run
    bool unreadable = false;   // there, but it couldn't be read (locked?): don't save over it
};
// A missing file gives defaults with existed = false. A broken one is renamed to <file>.bad and gives defaults.
// One that exists but can't be read gives defaults with existed = unreadable = true and is left where it is.
```

In `src/core/settings.cpp`, in `LoadSettings`, change `return {Settings{}, true};` in the can't-be-read branch (the one after the `Log("settings: %ls exists but can't be read; ...` line) to:

```cpp
        return {Settings{}, true, true};
```

Run the build and test command.
Expected: `100% tests passed, 0 tests failed out of 10`.

- [ ] **Step 3: One mode switch in the app**

In `src/app/app.h`, add at the end:

```cpp
// Turns Windows 8 mode on or off and saves the choice (tray menu; Settings pane). UI thread only.
void SetMode(bool on);
```

In `src/app/app.cpp`:

1. Below `Tray g_tray;` add:

```cpp
bool g_modeApplied = false;   // EnterMode worked: Windows' originals are saved, so auto-hide may be put back
```

2. In `EnterModeNow`, right after `const EnterResult r = EnterMode(RealWindowsSettings(), BackupPath());` add `g_modeApplied = r.ok;`.
3. In `ExitModeNow`, right after `StopMaximizer();` add `g_modeApplied = false;`.
4. Replace the body of `ShowMenu` with:

```cpp
    static bool showing = false;   // TrackPopupMenuEx runs its own message loop: a second click would nest menus
    if (showing) return;
    showing = true;
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kCmdToggleMode, g_settings.mode ? L"Exit Windows 8 mode" : L"Enter Windows 8 mode");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdQuit, L"Quit");
    SetForegroundWindow(hwnd);   // so the menu closes when the user clicks elsewhere
    const UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
    const UINT cmd = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN | align, at.x, at.y, hwnd, nullptr);
    DestroyMenu(menu);
    showing = false;
    if (cmd == kCmdToggleMode) SetMode(!g_settings.mode);
    else if (cmd == kCmdQuit) QuitNow();
```

5. In the `TaskbarCreated` branch of `WndProc`, replace these lines:

```cpp
        std::error_code ec;   // a backup proves Windows' originals are saved; without one, EnterMode failed
        if (g_settings.mode && std::filesystem::exists(BackupPath(), ec) && !w.readTaskbarAutoHide())
            w.writeTaskbarAutoHide(true);
```

with:

```cpp
        if (g_modeApplied && !w.readTaskbarAutoHide()) w.writeTaskbarAutoHide(true);
```

6. After the anonymous namespace's closing `}   // namespace`, before `int RunApp()`, add:

```cpp
void SetMode(bool on) {
    // v1 has no UI for the exclusions, so take any the user edited by hand since start. LoadSettings sets a broken
    // file aside as .bad; one that can't be read is left alone and not saved over.
    const LoadedSettings disk = LoadSettings(SettingsPath());
    if (!disk.unreadable) g_settings.maximizeExclusions = disk.settings.maximizeExclusions;
    g_settings.mode = on;
    if (disk.unreadable) Log("app: settings.json can't be read, so the mode change isn't saved");
    else SaveSettings(SettingsPath(), g_settings);
    on ? EnterModeNow() : ExitModeNow();
    UpdateTip();
}
```

- [ ] **Step 4: Watchdog fixes**

In `src/app/watchdog.cpp`:

1. Below `constexpr int kHungChecks = 2; ...` add:

```cpp
constexpr int kStartChecks = 6;    // checks with no window yet before a starting app counts as hung (30 s)
```

2. Replace `Supervise` with:

```cpp
// Waits for the app to exit. If its window stops answering, or never appears, kills it. Returns the exit code.
DWORD Supervise(const PROCESS_INFORMATION& app) {
    const auto kill = [&](const char* why) {
        Log("watchdog: %s, killing it", why);
        TerminateProcess(app.hProcess, kHungExitCode);
        WaitForSingleObject(app.hProcess, 5000);
    };
    int starting = 0, unanswered = 0;
    while (WaitForSingleObject(app.hProcess, kCheckMs) == WAIT_TIMEOUT) {
        const HWND w = FindAppWindow(app.dwProcessId);
        DWORD_PTR ignored = 0;
        if (!w) {
            if (++starting >= kStartChecks) kill("the app hasn't made its window");
        } else if (SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, kReplyMs, &ignored)) {
            unanswered = 0;
        } else if (++unanswered >= kHungChecks) {
            kill("the app isn't responding");
        }
    }
    DWORD code = 1;
    GetExitCodeProcess(app.hProcess, &code);
    return code;
}
```

3. In `RunWatchdog`, replace the `else` branch after `if (CreateProcessW(...)) { ... }` with:

```cpp
        } else {
            const DWORD error = GetLastError();   // before any other call can change it
            if (GetSystemMetrics(SM_SHUTTINGDOWN)) {   // sign-out: leave the mode's settings in place
                Log("watchdog: signing out; stopping");
                return 0;
            }
            Log("watchdog: can't start the app (error %lu)", error);   // counts like a crash
        }
```

- [ ] **Step 5: Say when the edge-swipe layout check refuses**

In `src/core/system.cpp`:

1. Replace the `// ponytail:` comment above `kLeftEdge` with:

```cpp
// ponytail: still assumed: the struct is 68 bytes (17 DWORDs), win32k saves synchronously inside the SET call,
// and a moved layout with no saved values yet is caught only by the check after a write. A registry-only write
// (ExitMode's fallback, SaveEdgeSwipes) also trips the read-time check until the next sign-in; that fails safe.
```

2. In `GetTouchSettings`, replace

```cpp
    if ((left && *left != t[kLeftEdge]) || (right && *right != t[kRightEdge])) return std::nullopt;
```

with:

```cpp
    if ((left && *left != t[kLeftEdge]) || (right && *right != t[kRightEdge])) {
        static bool logged = false;   // read often (every strip refresh): say it once
        if (!std::exchange(logged, true)) Log("edge swipes: saved and live values differ; leaving them alone");
        return std::nullopt;
    }
```

and add `#include <utility>` to the includes.

- [ ] **Step 6: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on. Run `system_check.exe` (Plan 2), then start metro11 with `Start-Process build\arm64-debug\src\app\metro11.exe`.
   Expected: `autohide=1 left=0 right=0`.
3. Ask the user to choose tray > "Exit Windows 8 mode", then tray > "Enter Windows 8 mode".
   Expected: each choice logs `app: exit mode, ok=1` or `app: enter mode, ok=1 ...`, and `settings.json` changes `"mode"` each time.
4. Restart Explorer: `taskkill /f /im explorer.exe`, then `explorer.exe`.
   Expected: the tray icon comes back, the taskbar still auto-hides, and the log says `app: Explorer restarted`.
5. Ask the user to choose tray > "Quit".
   Expected: `autohide=0 left=1 right=1` (the values from before).

- [ ] **Step 7: Commit**

```bash
git add src/core/settings.h src/core/settings.cpp src/core/settings_test.cpp src/core/system.cpp src/app/app.h src/app/app.cpp src/app/watchdog.cpp
git commit -m "fix: one mode switch; fold in plan 2's parked fixes"
```

---
### Task 3: Edge gesture logic moves into core; the prototype goes

**Files:**
- Move (`git mv`) from `prototypes/edge-spike/`:
  - `swipe.h` → `src/core/edge_swipe.h`
  - `swipe.cpp` → `src/core/edge_swipe.cpp`
  - `swipe_test.cpp` → `src/core/edge_swipe_test.cpp`
  - `strip_geometry.h` → `src/core/edge_geometry.h`
  - `strip_geometry.cpp` → `src/core/edge_geometry.cpp`
  - `strip_geometry_test.cpp` → `src/core/edge_geometry_test.cpp`
- Delete: the rest of `prototypes/edge-spike/`
- Modify: `CMakeLists.txt`, `src/core/CMakeLists.txt`, `docs/prototypes/edge-spike-findings.md`

**Interfaces:**
- Consumes: the prototype's tested code (Plan 1).
- Produces (later tasks use these exact names):

```cpp
enum class Edge { Left, Right };
enum class SwipeResult { Tap, Commit, Back, Cancel };
struct SwipeParams { float engageDip = 12, commitDip = 120, flickDipPerMs = 0.5f, backDip = 24; uint32_t tapMaxMs = 300; };
class EdgeSwipe {   // edge_swipe.h
public:
    explicit EdgeSwipe(SwipeParams p = {});
    void Down(float inwardDip, uint64_t ms);
    void Move(float inwardDip, uint64_t ms);
    SwipeResult Up(float inwardDip, uint64_t ms);
    bool Engaged() const;
    float MaxInward() const;
};
inline constexpr float kLeftStripDip = 8.0f, kRightStripDip = 6.0f;   // edge_geometry.h
RECT StripRect(Edge e, const RECT& monitor, UINT dpi, float widthDip);
float InwardDip(Edge e, const RECT& monitor, UINT dpi, POINT p);
bool StripShouldReturn(const RECT& strip, UINT dpi, float marginDip, POINT cursor);
```

This is a move, so the tests pass from the start: there is no red step. The top edge leaves the strip code: Windows swallows top-edge swipes before any window sees them (findings), so Plan 5 builds the top edge on Raw Input.

- [ ] **Step 1: Move the files and delete the prototype**

```bash
cd /mnt/d/git/metro11
git mv prototypes/edge-spike/swipe.h src/core/edge_swipe.h
git mv prototypes/edge-spike/swipe.cpp src/core/edge_swipe.cpp
git mv prototypes/edge-spike/swipe_test.cpp src/core/edge_swipe_test.cpp
git mv prototypes/edge-spike/strip_geometry.h src/core/edge_geometry.h
git mv prototypes/edge-spike/strip_geometry.cpp src/core/edge_geometry.cpp
git mv prototypes/edge-spike/strip_geometry_test.cpp src/core/edge_geometry_test.cpp
git rm -r -q prototypes/edge-spike
```

In `CMakeLists.txt`, delete the line `add_subdirectory(prototypes/edge-spike)`.

- [ ] **Step 2: Fix the moved files up**

`src/core/edge_swipe.h`:
- Replace the line `enum class Edge { Left, Right, Top };` with `enum class Edge { Left, Right };`.
- Change the comment on `engageDip` to `// inward travel before anything shows`.
- Above `class EdgeSwipe`, add:

```cpp
// Classifies one touch swipe from a screen edge. The thresholds were tried on the 2-in-1 and kept
// (docs/prototypes/edge-spike-findings.md).
```

In `src/core/edge_swipe.cpp` and `src/core/edge_swipe_test.cpp`, change `#include "swipe.h"` to `#include "edge_swipe.h"`.

Replace `src/core/edge_geometry.h` with:

```cpp
#pragma once
#include <windows.h>
#include "edge_swipe.h"

// Strip widths the user picked on the device (edge-spike findings): the right strip is thinner, so more of a
// scrollbar at the right edge stays draggable by touch.
inline constexpr float kLeftStripDip = 8.0f, kRightStripDip = 6.0f;

// Units are physical pixels unless a name ends in Dip.
// The strip along one edge of a monitor; width = max(1, lround(widthDip * dpi / 96)).
RECT StripRect(Edge e, const RECT& monitor, UINT dpi, float widthDip);
// Inward distance of p from the edge, in DIPs: float(pixel distance) * 96.0f / float(dpi).
float InwardDip(Edge e, const RECT& monitor, UINT dpi, POINT p);
// True once the cursor is more than marginDip from the strip: Chebyshev distance to the strip's nearest pixel
// (0 inside), converted to DIPs like InwardDip.
bool StripShouldReturn(const RECT& strip, UINT dpi, float marginDip, POINT cursor);
```

In `src/core/edge_geometry.cpp`, change `#include "strip_geometry.h"` to `#include "edge_geometry.h"` and replace `StripRect` and `InwardDip` with:

```cpp
RECT StripRect(Edge e, const RECT& m, UINT dpi, float widthDip) {
    const LONG w = std::max(1L, std::lround(widthDip * float(dpi) / 96.0f));
    return e == Edge::Left ? RECT{m.left, m.top, m.left + w, m.bottom} : RECT{m.right - w, m.top, m.right, m.bottom};
}

float InwardDip(Edge e, const RECT& m, UINT dpi, POINT p) {
    return e == Edge::Left ? ToDip(p.x - m.left, dpi) : ToDip(m.right - p.x, dpi);
}
```

In `src/core/edge_geometry_test.cpp`:
- Change `#include "strip_geometry.h"` to `#include "edge_geometry.h"`.
- Delete the two lines that use `Edge::Top`.
- Before `// a parked cursor ...`, add:

```cpp
    // the user's widths at 125% (120 dpi): right 6 DIP = 8 px (7.5 rounds up), left 8 DIP = 10 px
    CHECK(Same(StripRect(Edge::Right, RECT{0, 0, 1920, 1200}, 120, kRightStripDip), RECT{1912, 0, 1920, 1200}));
    CHECK(Same(StripRect(Edge::Left, RECT{0, 0, 1920, 1200}, 120, kLeftStripDip), RECT{0, 0, 10, 1200}));
```

- [ ] **Step 3: Build them in core**

Append to `src/core/CMakeLists.txt`:

```cmake
target_sources(metro11_core PRIVATE edge_swipe.cpp edge_geometry.cpp)
metro11_test(edge_swipe_test)
metro11_test(edge_geometry_test)
```

- [ ] **Step 4: Point Plan 5 at the deleted code**

In `docs/prototypes/edge-spike-findings.md`, below the `Device session on 2026-12-05, ...` line, add:

```markdown
The prototype's code was deleted in Plan 3; its swipe recognizer and strip geometry moved to `src/core/`. The Raw Input contact parsing for the top edge is still in git: `git show ed124f4:prototypes/edge-spike/main.cpp`, function `OnRawInput`.
```

- [ ] **Step 5: Build and test**

Run the build and test command.
Expected: `100% tests passed, 0 tests failed out of 8`: the prototype's four tests are gone, and `edge_swipe_test` and `edge_geometry_test` are new.

- [ ] **Step 6: Commit**

```bash
git add -A CMakeLists.txt prototypes src/core docs/prototypes/edge-spike-findings.md
git commit -m "refactor: move the edge swipe logic into core and delete the prototype"
```

---

### Task 4: The hot-corner model

**Files:**
- Create: `src/core/hot_corner.h`, `src/core/hot_corner.cpp`, `src/core/hot_corner_test.cpp`
- Modify: `src/core/CMakeLists.txt`

**Interfaces:**
- Consumes: nothing.
- Produces (Task 8 feeds it cursor samples):

```cpp
enum class CornerEvent { None, Hint, Open, Hide };
struct CornerParams { float cornerDip = 8, slideDip = 24, edgeDip = 8, barDip = 86; };
class HotCorner {
public:
    explicit HotCorner(CornerParams p = {});
    CornerEvent Update(float fromRight, float y, float height, bool outer);
    void Reset();
    bool Active() const;
};
```

Windows 8.1's right corners, for mouse, touchpad and pen:
- Reaching the top-right or bottom-right corner shows the charms hint.
- Sliding from there along the edge opens the bar.
- Leaving the bar's column hides either.

Two rules keep corners from blocking clicks:
- Only the last pixel column counts as the corner, and only at the desktop's outer edge.
- After a reset, the corner counts again only once the cursor has left it, so a resting cursor doesn't reopen what was just closed.

- [ ] **Step 1: Write the failing test `src/core/hot_corner_test.cpp`**

```cpp
#include "check.h"
#include "hot_corner.h"

int main() {
    const float h = 800;
    {   // top-right: hint; sliding down along the edge: open; leaving the bar's column: hide
        HotCorner c;
        CHECK(c.Update(300, 400, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 2, h, true) == CornerEvent::Hint);
        CHECK(c.Active());
        CHECK(c.Update(3, 20, h, true) == CornerEvent::None);    // 18 down: not yet
        CHECK(c.Update(2, 30, h, true) == CornerEvent::Open);    // 28 down, still at the edge
        CHECK(c.Update(60, 300, h, true) == CornerEvent::None);  // over the bar
        CHECK(c.Update(90, 300, h, true) == CornerEvent::Hide);  // left it
        CHECK(!c.Active());
    }
    {   // bottom-right, sliding up
        HotCorner c;
        CHECK(c.Update(0, 797, h, true) == CornerEvent::Hint);
        CHECK(c.Update(0, 770, h, true) == CornerEvent::Open);
    }
    {   // the hint alone goes when the cursor heads back into the app   [Review Focus 5]
        HotCorner c;
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        CHECK(c.Update(120, 5, h, true) == CornerEvent::Hide);
    }
    {   // sliding along but away from the edge doesn't open; back at the edge it does
        HotCorner c;
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        CHECK(c.Update(20, 40, h, true) == CornerEvent::None);
        CHECK(c.Update(1, 45, h, true) == CornerEvent::Open);
    }
    {   // not a corner: mid-edge, one step in, or a corner shared with another monitor   [Review Focus 5]
        HotCorner c;
        CHECK(c.Update(0, 400, h, true) == CornerEvent::None);
        CHECK(c.Update(2, 0, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 0, h, false) == CornerEvent::None);
    }
    {   // after a reset, the corner counts again only once the cursor has left it
        HotCorner c;
        CHECK(c.Update(0, 0, h, true) == CornerEvent::Hint);
        c.Reset();
        CHECK(!c.Active());
        CHECK(c.Update(0, 0, h, true) == CornerEvent::None);
        CHECK(c.Update(30, 200, h, true) == CornerEvent::None);
        CHECK(c.Update(0, 1, h, true) == CornerEvent::Hint);
    }
}
```

Append to `src/core/CMakeLists.txt`:

```cmake
target_sources(metro11_core PRIVATE hot_corner.cpp)
metro11_test(hot_corner_test)
```

- [ ] **Step 2: Add the header and an empty `hot_corner.cpp`, then run the test to see it fail**

`src/core/hot_corner.h`:

```cpp
#pragma once

// The right corners for the mouse, touchpad and pen (spec 9.3), as in Windows 8.1: reaching the top or bottom
// corner shows the charms hint; sliding from there along the edge opens the bar; leaving the bar's column hides
// either. Distances are DIPs. Fed with cursor samples about every 50 ms.
enum class CornerEvent { None, Hint, Open, Hide };

struct CornerParams {
    float cornerDip = 8;   // this close to the top or bottom is the corner
    float slideDip = 24;   // travel along the edge, from where the hint showed, that opens the bar
    float edgeDip = 8;     // ... counted while the cursor is this close to the right edge
    float barDip = 86;     // further than this from the right edge, the hint or the bar goes
};

class HotCorner {
public:
    explicit HotCorner(CornerParams p = {});
    // fromRight: distance from the monitor's last pixel column (0 = on it). y: from its top. outer: nothing lies
    // beyond this right edge (a corner between two monitors doesn't count).
    CornerEvent Update(float fromRight, float y, float height, bool outer);
    // The bar was opened or closed some other way. Back to idle; the corner counts again only after the cursor
    // has left it, so a cursor resting there doesn't reopen what was just closed.
    void Reset();
    bool Active() const;   // the hint or a mouse-opened bar is up

private:
    enum class State { Idle, Hint, Open };
    CornerParams p_;
    State state_ = State::Idle;
    bool armed_ = true;
    float startY_ = 0;
};
```

`src/core/hot_corner.cpp`, for now:

```cpp
#include "hot_corner.h"

HotCorner::HotCorner(CornerParams p) : p_(p) {}
CornerEvent HotCorner::Update(float, float, float, bool) { return CornerEvent::None; }
void HotCorner::Reset() {}
bool HotCorner::Active() const { return false; }
```

Run the build and test command.
Expected: `hot_corner_test` fails with `hot_corner_test.cpp(9): CHECK failed: c.Update(0, 2, h, true) == CornerEvent::Hint`.

- [ ] **Step 3: Implement**

Replace `src/core/hot_corner.cpp` with:

```cpp
#include "hot_corner.h"
#include <cmath>

HotCorner::HotCorner(CornerParams p) : p_(p) {}

CornerEvent HotCorner::Update(float fromRight, float y, float height, bool outer) {
    const bool inCorner = outer && fromRight < 1.0f && (y < p_.cornerDip || y > height - p_.cornerDip);
    switch (state_) {
    case State::Idle:
        if (!inCorner) armed_ = true;
        if (!inCorner || !armed_) return CornerEvent::None;
        state_ = State::Hint;
        startY_ = y;
        return CornerEvent::Hint;
    case State::Hint:
        if (fromRight > p_.barDip) break;
        if (fromRight <= p_.edgeDip && std::abs(y - startY_) >= p_.slideDip) {
            state_ = State::Open;
            return CornerEvent::Open;
        }
        return CornerEvent::None;
    case State::Open:
        if (fromRight > p_.barDip) break;
        return CornerEvent::None;
    }
    state_ = State::Idle;   // the cursor left the bar's column
    armed_ = true;
    return CornerEvent::Hide;
}

void HotCorner::Reset() {
    state_ = State::Idle;
    armed_ = false;
}

bool HotCorner::Active() const { return state_ != State::Idle; }
```

- [ ] **Step 4: Run the tests**

Run the build and test command.
Expected: `100% tests passed, 0 tests failed out of 9`.

- [ ] **Step 5: Commit**

```bash
git add src/core/hot_corner.h src/core/hot_corner.cpp src/core/hot_corner_test.cpp src/core/CMakeLists.txt
git commit -m "feat: add the hot-corner model for the charms hint"
```

---
### Task 5: Win+C and Win+I

**Files:**
- Create: `src/app/keys.h`, `src/app/keys.cpp`
- Modify: `src/app/app.cpp`, `src/app/CMakeLists.txt`

**Interfaces:**
- Consumes: `Log` (Plan 2).
- Produces:

```cpp
inline constexpr UINT kKeysMessage = WM_APP + 2;   // posted to the app's window; wParam: a Shortcut
enum class Shortcut : WPARAM { Charms = 1, Settings = 2 };
void StartKeys(HWND target);   // mode on
void StopKeys();               // mode off
```

- In `app.cpp`: `HWND g_hwnd` (the app's window), and `StartModeUi()` / `StopModeUi()`. These start and stop everything the mode runs besides Windows' settings; each later task adds its part there.

Windows 11 already owns Win+C and Win+I (Explorer registered them), so `RegisterHotKey` can't take them. A low-level keyboard hook sees them first.
- The hook runs on a thread of its own that does nothing else. A busy or hung UI thread never delays anyone's keys there, and a hook that answers late gets removed by Windows.
- When the hook takes C or I while Win is down, Windows would see Win pressed and released alone and open Start. So the hook also injects the unassigned key 0xE8, as AutoHotkey's "menu mask key" does.
- The hook ignores injected keys, so it never takes the Win+S or Win+A our own actions send (Task 6).

- [ ] **Step 1: Write `src/app/keys.h` and `src/app/keys.cpp`**

`src/app/keys.h`:

```cpp
#pragma once
#include <windows.h>

inline constexpr UINT kKeysMessage = WM_APP + 2;   // posted to the app's window; wParam: a Shortcut
enum class Shortcut : WPARAM { Charms = 1, Settings = 2 };

// While Windows 8 mode is on, Win+C (charms) and Win+I (Settings charm) come to `target` as kKeysMessage instead
// of going to Windows (spec 9.3). A low-level keyboard hook on a thread of its own, so a busy UI thread never
// delays anyone's typing. Keys meant for an elevated app never reach it: the spec's known limit.
void StartKeys(HWND target);
void StopKeys();
```

`src/app/keys.cpp`:

```cpp
#include "keys.h"
#include "files.h"

namespace {
HWND g_target = nullptr;
HANDLE g_thread = nullptr;
DWORD g_threadId = 0;
bool g_winDown = false;   // hook thread only
DWORD g_swallowed = 0;    // hook thread only: the key whose press we took, so its release goes too

bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// So that releasing Win doesn't open Start: Windows then sees Win with another key, not Win alone. 0xE8 is an
// unassigned virtual key; AutoHotkey's "menu mask key" uses it for the same reason.
void MaskWin() {
    INPUT in[2]{};
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = 0xE8;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

LRESULT CALLBACK Hook(int code, WPARAM wp, LPARAM lp) {
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
    if (code == HC_ACTION && !(k->flags & LLKHF_INJECTED)) {   // injected: MaskWin, our actions, or another tool
        const bool down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
        if (k->vkCode == VK_LWIN || k->vkCode == VK_RWIN) {
            g_winDown = down;
        } else if (!down && k->vkCode == g_swallowed) {
            g_swallowed = 0;
            return 1;
        } else if (down && g_winDown && (k->vkCode == 'C' || k->vkCode == 'I') && !Held(VK_CONTROL) &&
                   !Held(VK_MENU) && !Held(VK_SHIFT)) {
            if (g_swallowed != k->vkCode)   // the first press, not auto-repeat
                PostMessageW(g_target, kKeysMessage, WPARAM(k->vkCode == 'C' ? Shortcut::Charms : Shortcut::Settings), 0);
            g_swallowed = k->vkCode;
            MaskWin();
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

DWORD WINAPI Run(LPVOID) {
    const HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, Hook, GetModuleHandleW(nullptr), 0);
    if (!hook) Log("keys: can't hook the keyboard (error %lu)", GetLastError());
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {}   // low-level hooks are called inside this loop
    if (hook) UnhookWindowsHookEx(hook);
    return 0;
}
}   // namespace

void StartKeys(HWND target) {
    if (g_thread) return;
    g_target = target;
    g_thread = CreateThread(nullptr, 0, Run, nullptr, 0, &g_threadId);
}

void StopKeys() {
    if (!g_thread) return;
    // Fails until the thread has a message queue; it makes one at its first GetMessage.
    while (!PostThreadMessageW(g_threadId, WM_QUIT, 0, 0) && WaitForSingleObject(g_thread, 10) == WAIT_TIMEOUT) {}
    WaitForSingleObject(g_thread, INFINITE);
    CloseHandle(g_thread);
    g_thread = nullptr;
}
```

- [ ] **Step 2: Run them with the mode**

In `src/app/app.cpp`:

1. Add `#include "keys.h"`.
2. Above `UINT g_taskbarCreated = 0;` add `HWND g_hwnd = nullptr;`.
3. Above `void EnterModeNow()` add:

```cpp
// Everything the mode runs besides Windows' own settings. Both are safe to call when already done.
void StartModeUi() {
    StartMaximizer(g_settings.maximizeExclusions);
    StartKeys(g_hwnd);
}

void StopModeUi() {
    StopKeys();
    StopMaximizer();
}
```

4. In `EnterModeNow`, replace `StartMaximizer(g_settings.maximizeExclusions);` with `StartModeUi();`.
5. In `ExitModeNow`, replace `StopMaximizer();   // open windows stay maximized (spec 9.1)` with `StopModeUi();   // open windows stay maximized (spec 9.1)`.
6. In `WndProc`, above `if (msg == WM_CLOSE)`, add:

```cpp
    if (msg == kKeysMessage) {
        Log("app: %s", Shortcut(wp) == Shortcut::Charms ? "Win+C" : "Win+I");
        return 0;
    }
```

7. In `RunApp`, change `const HWND hwnd = CreateWindowExW(` to `g_hwnd = CreateWindowExW(`. Then change `g_tray.Add(hwnd, kTrayMessage);` to `g_tray.Add(g_hwnd, kTrayMessage);`.

Append to `src/app/CMakeLists.txt`:

```cmake
target_sources(metro11 PRIVATE keys.cpp)
```

- [ ] **Step 3: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 9`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it with `Start-Process build\arm64-debug\src\app\metro11.exe`.
3. Ask the user to try these keys:
   - Win+I: the Windows Settings app does not open.
   - Win+C: nothing opens.
   - Win alone: Start opens. Win again: Start closes.
   - Type a sentence in Notepad: no lag.
   Expected: the log has one `app: Win+I` and one `app: Win+C` line, and Start never opened after Win+I or Win+C.
4. Ask the user to choose tray > "Exit Windows 8 mode", then press Win+I.
   Expected: Windows Settings opens, and no new `app: Win+I` line appears.
5. Ask the user to close Settings and choose tray > "Quit".

- [ ] **Step 4: Commit**

```bash
git add src/app/keys.h src/app/keys.cpp src/app/app.cpp src/app/CMakeLists.txt
git commit -m "feat: take Win+C and Win+I while the mode is on"
```

---
### Task 6: The drawing foundation, the charms bar and the clock box (Win+C)

**Files:**
- Create: `src/app/ui.h`, `src/app/ui.cpp`, `src/app/motion.h`, `src/app/look.h`, `src/app/status.h`, `src/app/status.cpp`, `src/app/actions.h`, `src/app/actions.cpp`, `src/app/charms.h`, `src/app/charms.cpp`
- Create: `src/core/charms_layout.h`, `src/core/charms_layout.cpp`, `src/core/charms_layout_test.cpp`
- Modify: `src/app/app.cpp`, `src/app/CMakeLists.txt`, `src/core/CMakeLists.txt`

**Interfaces:**
- Consumes: `kKeysMessage`, `Shortcut`, `StartModeUi`/`StopModeUi`, `g_hwnd` (Task 5); `Log` (Plan 2).
- Produces:
  - `ui.h`: everything below. Later tasks draw with it.
  - `charms.h`: `CharmsToggle()`, `CloseBar(bool)`, `CloseCharms(bool)`, `CharmsShowing()`, `WarmCharms()`.
  - `actions.h`: `enum class Action { Search, Start, Settings }`, `void Do(Action, HMONITOR)`. Task 9 adds the quick buttons' actions.
  - `status.h`: `TimeText()`, `DayText()`, `DateText()`, `GetNetwork()`, `GetBattery()`.
  - `charms_layout.h`: `kCharmCount`, `CharmCenterY(int, float, float)`, `CharmAt(float, float, float)`.

How the drawing works:
- The UI thread gets a DispatcherQueue and one compositor.
- Each of our windows (`ui::Layer`) is a `WS_EX_NOREDIRECTIONBITMAP` topmost tool window with a `DesktopWindowTarget`. Its root visual is scaled for the monitor's DPI, so everything inside is in DIPs (WinJS's pixels).
- Text and icons are drawn by Direct2D/DirectWrite into `CompositionDrawingSurface`s, once per opening. A lost GPU device (sleep, driver update) is replaced on the next draw, and nothing caches pixels across openings, so nothing stays blank.
- Animations are composition key-frame animations, so they run on the system compositor even when our thread is busy.

Windows only lets the process that got the last input take the foreground.
- After a touch on our own strip (Task 7), that's us.
- After Win+C (seen by our hook, but delivered to nobody), it isn't. So `ui::Activate` retries after a no-op `SendInput` mouse event, which makes our process the last input's source.
- If that still fails, the bar shows but doesn't get the keyboard, and the log says so.

Light dismiss (the user's decision): the bar takes the foreground. When anything else becomes active (a tap or click outside, Windows Search, Start), `WM_ACTIVATE` closes the bar, and that tap still reaches its target.

- [ ] **Step 1: Write the failing layout test `src/core/charms_layout_test.cpp`**

```cpp
#include "check.h"
#include "charms_layout.h"

int main() {
    CHECK(CharmCenterY(1, 800, 100) == 400);   // Start in the middle
    CHECK(CharmCenterY(0, 800, 100) == 300 && CharmCenterY(2, 800, 100) == 500);
    CHECK(CharmAt(400, 800, 100) == 1);
    CHECK(CharmAt(260, 800, 100) == 0);    // 40 above Search's centre
    CHECK(CharmAt(549, 800, 100) == 2);
    CHECK(CharmAt(240, 800, 100) == -1);   // above the charms
    CHECK(CharmAt(560, 800, 100) == -1);   // below them
}
```

`src/core/charms_layout.h`:

```cpp
#pragma once

// The charms bar's three charms (Search, Start, Settings), centred on the bar's height with Start in the middle.
inline constexpr int kCharmCount = 3;
float CharmCenterY(int index, float barHeight, float pitch);   // DIPs from the bar's top
int CharmAt(float y, float barHeight, float pitch);           // the charm at y, or -1
```

`src/core/charms_layout.cpp`, for now:

```cpp
#include "charms_layout.h"

float CharmCenterY(int, float, float) { return 0; }
int CharmAt(float, float, float) { return -1; }
```

Append to `src/core/CMakeLists.txt`:

```cmake
target_sources(metro11_core PRIVATE charms_layout.cpp)
metro11_test(charms_layout_test)
```

Run the build and test command.
Expected: `charms_layout_test` fails with `charms_layout_test.cpp(5): CHECK failed: CharmCenterY(1, 800, 100) == 400`.

- [ ] **Step 2: Implement the layout**

Replace `src/core/charms_layout.cpp` with:

```cpp
#include "charms_layout.h"
#include <cmath>

float CharmCenterY(int index, float barHeight, float pitch) { return barHeight / 2 + float(index - 1) * pitch; }

int CharmAt(float y, float barHeight, float pitch) {
    const int i = int(std::lround((y - barHeight / 2) / pitch)) + 1;
    return i >= 0 && i < kCharmCount && std::abs(y - CharmCenterY(i, barHeight, pitch)) <= pitch / 2 ? i : -1;
}
```

Run the build and test command.
Expected: `100% tests passed, 0 tests failed out of 10`.

- [ ] **Step 3: Write `src/app/motion.h` and `src/app/look.h`**

`src/app/motion.h`:

```cpp
#pragma once

// Windows 8.1 motion, starting from WinJS Animations.js (MIT; spec section 10). DIPs and ms. Opacity changes are
// linear; everything else uses the main easing curve. Plan 6 matches them against Windows 8.1 frame by frame.
namespace motion {
inline constexpr float kEaseX1 = 0.1f, kEaseY1 = 0.9f, kEaseX2 = 0.2f, kEaseY2 = 1.0f;   // cubic-bezier(0.1, 0.9, 0.2, 1)
inline constexpr float kPanelDip = 364;   // panels in and out: the charms panes
inline constexpr int kPanelMs = 550;
inline constexpr float kEdgeUiDip = 70;   // edge UI in and out: the charms bar
inline constexpr int kEdgeUiMs = 367;
inline constexpr float kPopupDip = 50;    // popups in: menus
inline constexpr int kPopupMs = 367, kPopupFadeMs = 83;
inline constexpr float kPressScale = 0.975f;   // press down and up: buttons
inline constexpr int kPressMs = 167;
inline constexpr int kFadeInMs = 250, kFadeOutMs = 167;
}   // namespace motion
```

`src/app/look.h`:

```cpp
#pragma once
#include <cstdint>

// The Windows 8.1 look (spec section 10; mockups charms.html and visual-style.html, option A). Sizes are DIPs and
// starting values: Plan 6 measures Windows 8.1 references and tunes them here. Colours are 0xAARRGGBB.
namespace look {
inline constexpr wchar_t kFont[] = L"Segoe UI";
inline constexpr wchar_t kIconFont[] = L"Segoe Fluent Icons";   // ships with Windows 11
inline constexpr uint32_t kText = 0xFFFFFFFF, kDimText = 0x99FFFFFF;
inline constexpr uint32_t kHover = 0x26FFFFFF, kPressed = 0x4DFFFFFF;   // laid over an item
inline constexpr float kSwipeBackDip = 30;   // a drag this far to the right closes the bar or a pane

// Charms bar: solid black, full height, three charms around the middle.
inline constexpr float kBarWidth = 86, kCharmPitch = 100;
inline constexpr float kCharmIcon = 30, kCharmIconBox = 40, kCharmIconTop = -34;   // box top, from the charm's centre
inline constexpr float kCharmLabel = 14.67f, kCharmLabelBox = 22, kCharmLabelTop = 10;
inline constexpr uint32_t kBarColor = 0xFF111111;

// Clock box: bottom-left while the bar is open.
inline constexpr float kClockLeft = 48, kClockBottom = 56, kClockHeight = 120, kClockPadX = 24, kClockGap = 16;
inline constexpr float kClockTime = 80, kClockDate = 20, kClockIcon = 22;
inline constexpr uint32_t kClockColor = 0xE0000000;
}   // namespace look

// Segoe Fluent Icons code points.
namespace glyph {
inline constexpr wchar_t kSearch = 0xE721, kSettings = 0xE713, kWifi = 0xE701, kEthernet = 0xE839;
inline constexpr wchar_t kBattery0 = 0xE850, kBatteryFull = 0xE83F;   // Battery0..Battery9 are E850..E859
}   // namespace glyph
```

- [ ] **Step 4: Write `src/app/ui.h`**

```cpp
#pragma once
#include <windows.h>
#include <unknwn.h>   // before C++/WinRT, so it can use classic COM interfaces
#include <d2d1_1.h>
#include <dwrite.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.h>
#include <cstdint>
#include <functional>
#include <string_view>

// Our own UI's drawing and motion (spec section 13): Windows.UI.Composition visuals, with Direct2D and DirectWrite
// drawn into composition surfaces. UI thread only. Sizes and positions are DIPs unless a name says px.
namespace ui {
namespace wuc = winrt::Windows::UI::Composition;

// Once, on the UI thread, after winrt::init_apartment(single_threaded): DispatcherQueue, compositor, devices.
void Init();
wuc::Compositor Compositor();

struct Monitor {
    RECT px{};            // the monitor in physical pixels
    float scale = 1;      // its DPI / 96
    float w = 0, h = 0;   // its size in DIPs
};
Monitor MonitorOf(HMONITOR m);
float Snap(float dip, float scale);   // to the nearest whole pixel, so drawn text stays sharp

using DrawFn = std::function<void(ID2D1DeviceContext*)>;
// A sprite of w x h DIPs (rounded up to whole pixels), drawn once by `draw` in DIPs at `scale`.
wuc::SpriteVisual Sprite(float w, float h, float scale, const DrawFn& draw);
wuc::SpriteVisual Fill(float w, float h, uint32_t argb);   // a plain colour
winrt::Windows::UI::Color ColorOf(uint32_t argb);

// For DrawFn bodies.
void FillRect(ID2D1DeviceContext* dc, D2D1_RECT_F r, uint32_t argb);
void Text(ID2D1DeviceContext* dc, std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight, D2D1_RECT_F box,
          uint32_t argb, DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING,
          DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
float TextWidth(std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight);
void Glyph(ID2D1DeviceContext* dc, wchar_t glyph, float size, D2D1_RECT_F box, uint32_t argb);   // centred in box
void StartLogo(ID2D1DeviceContext* dc, D2D1_RECT_F box, float size, uint32_t argb);   // our four-pane logo, centred

// Motion with motion.h's values. Move slides one channel (L"Offset.X" or L"Offset.Y") on the main curve from where
// the visual is now; Fade is linear; Press scales to 0.975 and back around the visual's centre.
void Move(const wuc::Visual& v, const wchar_t* channel, float to, int ms);
void Fade(const wuc::Visual& v, float to, int ms);
void Press(const wuc::Visual& v, bool down);
void JumpX(const wuc::Visual& v, float x);         // at once, stopping any slide
void JumpOpacity(const wuc::Visual& v, float o);   // at once, stopping any fade
// Runs `start`, then `done` on the UI thread once every animation `start` began has finished.
void Then(const std::function<void()>& start, std::function<void()> done);

// Foreground. Windows only lets the process that got the last input take it; Activate tries plainly, then again
// after a no-op mouse input, which makes us that process.
bool Activate(HWND w);
bool IsOurs(HWND w);          // a window of this process
void RememberForeground();    // before we take the foreground: the window to give it back to
void RestoreForeground();     // give it back, if one of ours still has it

// A borderless topmost tool window showing a composition visual tree. Hidden until Show. Lives as long as the app.
class Layer {
public:
    using Handler = std::function<bool(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result)>;   // true: handled
    Layer(DWORD exStyle, Handler handler);   // exStyle adds to NOREDIRECTIONBITMAP | TOPMOST | TOOLWINDOW
    Layer(const Layer&) = delete;
    Layer& operator=(const Layer&) = delete;
    HWND Hwnd() const { return hwnd_; }
    wuc::ContainerVisual Root() const { return root_; }
    // Covers `rect` (DIPs from the monitor's top-left) of `monitor`. The root is scaled for the monitor's DPI and
    // shifted, so its children keep monitor-relative DIP positions whatever part of the monitor is covered.
    void Place(HMONITOR monitor, D2D1_RECT_F rect);
    bool Show(bool activate);   // false: Windows refused the foreground
    void Hide();
    D2D1_POINT_2F ToDip(POINT screenPx) const;   // a pointer position, in DIPs from the monitor's top-left

private:
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    HWND hwnd_ = nullptr;
    Handler handler_;
    wuc::Desktop::DesktopWindowTarget target_{nullptr};
    wuc::ContainerVisual root_{nullptr};
    RECT monitorPx_{};
    float scale_ = 1;
};
}   // namespace ui
```

- [ ] **Step 5: Write `src/app/ui.cpp`**

```cpp
#include "ui.h"
#include <DispatcherQueue.h>
#include <d3d11.h>
#include <dxgi.h>
#include <shellscalingapi.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.System.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include "files.h"
#include "look.h"
#include "motion.h"

namespace ui {
namespace {
namespace abi = ABI::Windows::UI::Composition;
namespace dx = winrt::Windows::Graphics::DirectX;

winrt::Windows::System::DispatcherQueueController g_queue{nullptr};
wuc::Compositor g_compositor{nullptr};
wuc::CompositionGraphicsDevice g_graphics{nullptr};
wuc::CompositionEasingFunction g_ease{nullptr}, g_linear{nullptr};
winrt::com_ptr<ID2D1Factory1> g_d2d;
winrt::com_ptr<IDWriteFactory> g_dwrite;
winrt::com_ptr<ID2D1PathGeometry> g_logo;
HWND g_previous = nullptr;

// Direct2D on a new Direct3D device: the GPU's, or WARP (software) if the GPU can't make one.
winrt::com_ptr<ID2D1Device> NewDevice() {
    winrt::com_ptr<ID3D11Device> d3d;
    HRESULT hr = E_FAIL;
    for (const D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        hr = D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
                               d3d.put(), nullptr, nullptr);
        if (SUCCEEDED(hr)) break;
    }
    winrt::check_hresult(hr);
    winrt::com_ptr<ID2D1Device> d2d;
    winrt::check_hresult(g_d2d->CreateDevice(d3d.as<IDXGIDevice>().get(), d2d.put()));
    return d2d;
}

// Draws into `surface`. After a GPU reset or removal (driver update, sleep), moves drawing to a new device first.
void Draw(const wuc::CompositionDrawingSurface& surface, float scale, const DrawFn& draw) {
    const auto interop = surface.as<abi::ICompositionDrawingSurfaceInterop>();
    winrt::com_ptr<ID2D1DeviceContext> dc;
    POINT offset{};
    HRESULT hr = interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), dc.put_void(), &offset);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        Log("ui: the graphics device was lost; making a new one");
        winrt::check_hresult(g_graphics.as<abi::ICompositionGraphicsDeviceInterop>()->SetRenderingDevice(NewDevice().get()));
        hr = interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), dc.put_void(), &offset);
    }
    if (FAILED(hr)) {
        Log("ui: can't draw (0x%08lx)", static_cast<unsigned long>(hr));
        return;
    }
    dc->SetDpi(96.0f * scale, 96.0f * scale);   // from here on, the drawing code works in DIPs
    dc->SetTransform(D2D1::Matrix3x2F::Translation(float(offset.x) / scale, float(offset.y) / scale));
    dc->Clear(D2D1::ColorF(0, 0.0f));
    draw(dc.get());
    interop->EndDraw();
}

winrt::com_ptr<IDWriteTextFormat> Format(const wchar_t* font, float size, DWRITE_FONT_WEIGHT weight) {
    winrt::com_ptr<IDWriteTextFormat> f;
    winrt::check_hresult(g_dwrite->CreateTextFormat(font, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                                    DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", f.put()));
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    winrt::com_ptr<IDWriteInlineObject> ellipsis;   // a long name ends in "..." instead of running out of its box
    if (SUCCEEDED(g_dwrite->CreateEllipsisTrimmingSign(f.get(), ellipsis.put()))) f->SetTrimming(&trimming, ellipsis.get());
    return f;
}

winrt::com_ptr<ID2D1SolidColorBrush> Brush(ID2D1DeviceContext* dc, uint32_t argb) {
    winrt::com_ptr<ID2D1SolidColorBrush> b;
    winrt::check_hresult(dc->CreateSolidColorBrush(D2D1::ColorF(argb & 0xFFFFFF, float(argb >> 24) / 255.0f), b.put()));
    return b;
}

void Write(ID2D1DeviceContext* dc, std::wstring_view text, const wchar_t* font, float size, DWRITE_FONT_WEIGHT weight,
           D2D1_RECT_F box, uint32_t argb, DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign) {
    const auto format = Format(font, size, weight);
    format->SetTextAlignment(align);
    format->SetParagraphAlignment(valign);
    dc->DrawText(text.data(), UINT32(text.size()), format.get(), box, Brush(dc, argb).get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
}   // namespace

void Init() {
    const DispatcherQueueOptions options{sizeof options, DQTYPE_THREAD_CURRENT, DQTAT_COM_STA};
    winrt::check_hresult(CreateDispatcherQueueController(
        options, reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(g_queue))));
    g_compositor = wuc::Compositor();
    g_ease = g_compositor.CreateCubicBezierEasingFunction({motion::kEaseX1, motion::kEaseY1},
                                                          {motion::kEaseX2, motion::kEaseY2});
    g_linear = g_compositor.CreateLinearEasingFunction();
    winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2d.put()));
    winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                             reinterpret_cast<IUnknown**>(g_dwrite.put())));
    winrt::check_hresult(g_compositor.as<abi::ICompositorInterop>()->CreateGraphicsDevice(
        NewDevice().get(), reinterpret_cast<abi::ICompositionGraphicsDevice**>(winrt::put_abi(g_graphics))));
    // The Start charm's logo: four quads in the 24-unit box of the mockup the user chose (visual-style.html).
    winrt::check_hresult(g_d2d->CreatePathGeometry(g_logo.put()));
    winrt::com_ptr<ID2D1GeometrySink> sink;
    winrt::check_hresult(g_logo->Open(sink.put()));
    const D2D1_POINT_2F quads[4][4] = {{{3, 5.5f}, {10, 4.5f}, {10, 11.5f}, {3, 11.5f}},
                                       {{11, 4.3f}, {21, 3}, {21, 11.5f}, {11, 11.5f}},
                                       {{3, 12.5f}, {10, 12.5f}, {10, 19.5f}, {3, 18.5f}},
                                       {{11, 12.5f}, {21, 12.5f}, {21, 21}, {11, 19.7f}}};
    for (const auto& q : quads) {
        sink->BeginFigure(q[0], D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLines(q + 1, 3);
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    winrt::check_hresult(sink->Close());
}

wuc::Compositor Compositor() { return g_compositor; }

Monitor MonitorOf(HMONITOR m) {
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    UINT dpiX = 96, dpiY = 96;
    GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpiX, &dpiY);
    const float scale = float(dpiX) / 96.0f;
    return {mi.rcMonitor, scale, float(mi.rcMonitor.right - mi.rcMonitor.left) / scale,
            float(mi.rcMonitor.bottom - mi.rcMonitor.top) / scale};
}

float Snap(float dip, float scale) { return std::round(dip * scale) / scale; }

wuc::SpriteVisual Sprite(float w, float h, float scale, const DrawFn& draw) {
    const float wPx = std::max(1.0f, std::ceil(w * scale)), hPx = std::max(1.0f, std::ceil(h * scale));
    const wuc::CompositionDrawingSurface surface = g_graphics.CreateDrawingSurface(
        {wPx, hPx}, dx::DirectXPixelFormat::B8G8R8A8UIntNormalized, dx::DirectXAlphaMode::Premultiplied);
    Draw(surface, scale, draw);
    wuc::SpriteVisual sprite = g_compositor.CreateSpriteVisual();
    sprite.Brush(g_compositor.CreateSurfaceBrush(surface));
    sprite.Size({wPx / scale, hPx / scale});
    return sprite;
}

winrt::Windows::UI::Color ColorOf(uint32_t argb) {
    return {uint8_t(argb >> 24), uint8_t(argb >> 16), uint8_t(argb >> 8), uint8_t(argb)};
}

wuc::SpriteVisual Fill(float w, float h, uint32_t argb) {
    wuc::SpriteVisual v = g_compositor.CreateSpriteVisual();
    v.Brush(g_compositor.CreateColorBrush(ColorOf(argb)));
    v.Size({w, h});
    return v;
}

void FillRect(ID2D1DeviceContext* dc, D2D1_RECT_F r, uint32_t argb) { dc->FillRectangle(r, Brush(dc, argb).get()); }

void Text(ID2D1DeviceContext* dc, std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight, D2D1_RECT_F box,
          uint32_t argb, DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign) {
    Write(dc, text, look::kFont, size, weight, box, argb, align, valign);
}

float TextWidth(std::wstring_view text, float size, DWRITE_FONT_WEIGHT weight) {
    winrt::com_ptr<IDWriteTextLayout> layout;
    if (FAILED(g_dwrite->CreateTextLayout(text.data(), UINT32(text.size()), Format(look::kFont, size, weight).get(),
                                          1e4f, 1e3f, layout.put())))
        return 0;
    DWRITE_TEXT_METRICS m{};
    layout->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}

void Glyph(ID2D1DeviceContext* dc, wchar_t glyph, float size, D2D1_RECT_F box, uint32_t argb) {
    Write(dc, std::wstring_view(&glyph, 1), look::kIconFont, size, DWRITE_FONT_WEIGHT_NORMAL, box, argb,
          DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void StartLogo(ID2D1DeviceContext* dc, D2D1_RECT_F box, float size, uint32_t argb) {
    D2D1::Matrix3x2F old;
    dc->GetTransform(&old);
    const float x = (box.left + box.right - size) / 2, y = (box.top + box.bottom - size) / 2;
    dc->SetTransform(D2D1::Matrix3x2F::Scale(size / 24, size / 24) * D2D1::Matrix3x2F::Translation(x, y) * old);
    dc->FillGeometry(g_logo.get(), Brush(dc, argb).get());
    dc->SetTransform(old);
}

void Move(const wuc::Visual& v, const wchar_t* channel, float to, int ms) {
    const auto a = g_compositor.CreateScalarKeyFrameAnimation();
    a.InsertKeyFrame(1.0f, to, g_ease);
    a.Duration(std::chrono::milliseconds(ms));
    v.StartAnimation(channel, a);
}

void Fade(const wuc::Visual& v, float to, int ms) {
    const auto a = g_compositor.CreateScalarKeyFrameAnimation();
    a.InsertKeyFrame(1.0f, to, g_linear);
    a.Duration(std::chrono::milliseconds(ms));
    v.StartAnimation(L"Opacity", a);
}

void Press(const wuc::Visual& v, bool down) {
    const auto size = v.Size();
    v.CenterPoint({size.x / 2, size.y / 2, 0.0f});
    const float s = down ? motion::kPressScale : 1.0f;
    const auto a = g_compositor.CreateVector3KeyFrameAnimation();
    a.InsertKeyFrame(1.0f, {s, s, 1.0f}, g_ease);
    a.Duration(std::chrono::milliseconds(motion::kPressMs));
    v.StartAnimation(L"Scale", a);
}

void JumpX(const wuc::Visual& v, float x) {
    v.StopAnimation(L"Offset.X");
    auto o = v.Offset();
    o.x = x;
    v.Offset(o);
}

void JumpOpacity(const wuc::Visual& v, float o) {
    v.StopAnimation(L"Opacity");
    v.Opacity(o);
}

void Then(const std::function<void()>& start, std::function<void()> done) {
    const auto batch = g_compositor.CreateScopedBatch(wuc::CompositionBatchTypes::Animation);
    start();
    batch.End();
    batch.Completed([done = std::move(done)](auto&&, auto&&) { done(); });
}

bool IsOurs(HWND w) {
    DWORD pid = 0;
    return w && GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId();
}

bool Activate(HWND w) {
    if (SetForegroundWindow(w)) return true;
    INPUT input{};
    input.type = INPUT_MOUSE;   // moves nothing, clicks nothing
    SendInput(1, &input, sizeof input);
    return SetForegroundWindow(w) != FALSE;
}

void RememberForeground() {
    const HWND f = GetForegroundWindow();
    if (!IsOurs(f)) g_previous = f;
}

void RestoreForeground() {
    if (IsOurs(GetForegroundWindow()) && g_previous && IsWindow(g_previous)) SetForegroundWindow(g_previous);
}

Layer::Layer(DWORD exStyle, Handler handler) : handler_(std::move(handler)) {
    static const bool registered = [] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = Proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"metro11-layer";
        return RegisterClassW(&wc) != 0;
    }();
    if (!registered) Log("ui: can't register the window class (error %lu)", GetLastError());
    hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | exStyle, L"metro11-layer", L"",
                            WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), this);
    winrt::check_hresult(g_compositor.as<abi::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
        hwnd_, TRUE, reinterpret_cast<abi::Desktop::IDesktopWindowTarget**>(winrt::put_abi(target_))));
    root_ = g_compositor.CreateContainerVisual();
    target_.Root(root_);
}

LRESULT CALLBACK Layer::Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE)
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* self = reinterpret_cast<Layer*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    LRESULT result = 0;
    if (self && self->handler_ && self->handler_(msg, wp, lp, result)) return result;
    const bool noActivate = (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_NOACTIVATE) != 0;
    if (noActivate && msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (noActivate && msg == WM_POINTERACTIVATE) return PA_NOACTIVATE;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void Layer::Place(HMONITOR monitor, D2D1_RECT_F r) {
    const Monitor m = MonitorOf(monitor);
    monitorPx_ = m.px;
    scale_ = m.scale;
    const int left = int(std::lround(r.left * m.scale)), top = int(std::lround(r.top * m.scale));
    const int right = int(std::lround(r.right * m.scale)), bottom = int(std::lround(r.bottom * m.scale));
    SetWindowPos(hwnd_, HWND_TOPMOST, m.px.left + left, m.px.top + top, right - left, bottom - top, SWP_NOACTIVATE);
    root_.Scale({m.scale, m.scale, 1.0f});
    root_.Offset({float(-left), float(-top), 0.0f});
}

bool Layer::Show(bool activate) {
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return !activate || Activate(hwnd_);
}

void Layer::Hide() { ShowWindow(hwnd_, SW_HIDE); }

D2D1_POINT_2F Layer::ToDip(POINT p) const {
    return {float(p.x - monitorPx_.left) / scale_, float(p.y - monitorPx_.top) / scale_};
}
}   // namespace ui
```

- [ ] **Step 6: Write `src/app/status.h`, `src/app/status.cpp`, `src/app/actions.h` and `src/app/actions.cpp`**

`src/app/status.h`:

```cpp
#pragma once
#include <string>

// Values the charms show (spec 9.4), read when they open.
std::wstring TimeText();   // "10:42": the user's format without AM/PM, as Windows 8.1's clock box showed it
std::wstring DayText();    // "Thursday"
std::wstring DateText();   // "December 11", in the user's month-day order

struct Network {
    bool connected = false, wifi = false;
    std::wstring name;   // the Wi-Fi network, or the connection's profile name
};
Network GetNetwork();   // needs no location permission (probe, 2026-12-11)

struct Battery {
    bool present = false;
    int percent = 0;
};
Battery GetBattery();
```

`src/app/status.cpp`:

```cpp
#include "status.h"
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include "files.h"

std::wstring TimeText() {
    wchar_t text[64] = L"";
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS | TIME_NOTIMEMARKER, nullptr, nullptr, text, 64);
    return text;
}

std::wstring DayText() {
    wchar_t text[64] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, nullptr, L"dddd", text, 64, nullptr);
    return text;
}

std::wstring DateText() {
    wchar_t text[64] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_MONTHDAY, nullptr, nullptr, text, 64, nullptr);
    return text;
}

Network GetNetwork() {
    using namespace winrt::Windows::Networking::Connectivity;
    Network n;
    try {
        const ConnectionProfile p = NetworkInformation::GetInternetConnectionProfile();
        if (!p) return n;
        n.connected = true;
        n.wifi = p.IsWlanConnectionProfile();
        n.name = std::wstring(n.wifi ? p.WlanConnectionProfileDetails().GetConnectedSsid() : p.ProfileName());
    } catch (const winrt::hresult_error& e) {
        Log("status: no network details (0x%08lx)", static_cast<unsigned long>(e.code().value));
    }
    return n;
}

Battery GetBattery() {
    SYSTEM_POWER_STATUS s{};
    if (!GetSystemPowerStatus(&s) || (s.BatteryFlag & 128) || s.BatteryLifePercent > 100) return {};   // 128: none
    return {true, s.BatteryLifePercent};
}
```

`src/app/actions.h`:

```cpp
#pragma once
#include <windows.h>

// Every charm and quick-button action goes through Do (spec 9.4), so our own panes can replace Windows' panels later.
enum class Action { Search, Start, Settings };
void Do(Action action, HMONITOR monitor);   // monitor: where our own UI opens
```

`src/app/actions.cpp`:

```cpp
#include "actions.h"
#include <initializer_list>
#include <iterator>
#include <vector>
#include "files.h"

namespace {
INPUT Key(WORD vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (vk == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    return in;
}

// Presses the keys in order, then lets go in reverse. Our keyboard hook ignores injected keys.
void SendKeys(std::initializer_list<WORD> keys) {
    std::vector<INPUT> in;
    for (const WORD vk : keys) in.push_back(Key(vk, false));
    for (auto it = std::rbegin(keys); it != std::rend(keys); ++it) in.push_back(Key(*it, true));
    if (SendInput(UINT(in.size()), in.data(), sizeof(INPUT)) != in.size())
        Log("actions: Windows didn't take the keys (error %lu)", GetLastError());
}
}   // namespace

void Do(Action action, [[maybe_unused]] HMONITOR monitor) {
    switch (action) {
    case Action::Search:
        SendKeys({VK_LWIN, 'S'});   // Windows Search [U]
        break;
    case Action::Start:
        SendKeys({VK_LWIN});   // Windows' own Start, until ours (Plan 4)
        break;
    case Action::Settings:
        Log("actions: the Settings pane arrives in Task 9");
        break;
    }
}
```

- [ ] **Step 7: Write `src/app/charms.h` and `src/app/charms.cpp`**

`src/app/charms.h`:

```cpp
#pragma once
#include <windows.h>

// The charms bar (Search, Start, Settings) and the clock box (spec 9.4). UI thread only.
// Win+C: opens the bar on the foreground window's monitor, or closes whatever of ours is open.
void CharmsToggle();
// The bar and the clock box only.
void CloseBar(bool animate);
// Everything of ours that opens from the charms. animate false: at once (mode exit, display change).
void CloseCharms(bool animate);
bool CharmsShowing();
// At mode start: draw once, so the first swipe doesn't wait for fonts and the GPU.
void WarmCharms();
```

`src/app/charms.cpp`:

```cpp
#include "charms.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include "actions.h"
#include "charms_layout.h"
#include "files.h"
#include "look.h"
#include "motion.h"
#include "status.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;
using Clock = std::chrono::steady_clock;

enum class State { Hidden, Open };
constexpr Action kCharmActions[kCharmCount] = {Action::Search, Action::Start, Action::Settings};
constexpr const wchar_t* kCharmNames[kCharmCount] = {L"Search", L"Start", L"Settings"};

State g_state = State::Hidden;
HMONITOR g_monitor = nullptr;
ui::Monitor g_mon{};
int g_focus = -1, g_hover = -1, g_pressed = -1;   // a charm, or -1
float g_downX = 0, g_downY = 0;                   // where the press on the bar began
unsigned g_generation = 0;                        // so an old close animation can't hide a newer opening
float g_drawnScale = 0;                           // the scale the charm sprites were drawn at

std::unique_ptr<ui::Layer> g_bar, g_clock;
wuc::ContainerVisual g_panel{nullptr};   // the bar's content; its Offset.x slides it in and out
wuc::SpriteVisual g_background{nullptr}, g_highlight{nullptr};
std::array<wuc::SpriteVisual, kCharmCount> g_icons{nullptr, nullptr, nullptr};
std::array<wuc::SpriteVisual, kCharmCount> g_labels{nullptr, nullptr, nullptr};
wuc::ContainerVisual g_clockPanel{nullptr};

float RestX() { return g_mon.w - look::kBarWidth; }   // the panel's x with the bar fully in
float OutX() { return g_mon.w; }                      // ... and fully out

double MsSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

wchar_t BatteryGlyph(int percent) {
    return percent >= 100 ? glyph::kBatteryFull : wchar_t(glyph::kBattery0 + percent / 10);
}

void SetHighlight() {
    const int i = g_pressed >= 0 ? g_pressed : g_hover >= 0 ? g_hover : g_focus;
    g_highlight.IsVisible(i >= 0);
    if (i < 0) return;
    const float top = CharmCenterY(i, g_mon.h, look::kCharmPitch) - look::kCharmPitch / 2;
    g_highlight.Offset({0, ui::Snap(top, g_mon.scale), 0});
    g_highlight.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(i == g_pressed ? look::kPressed : look::kHover));
}

bool BarMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);

void Create() {
    g_bar = std::make_unique<ui::Layer>(0, BarMessage);
    g_clock = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, nullptr);
    g_panel = ui::Compositor().CreateContainerVisual();
    g_bar->Root().Children().InsertAtTop(g_panel);
    g_background = ui::Fill(look::kBarWidth, 1, look::kBarColor);
    g_panel.Children().InsertAtTop(g_background);
    g_highlight = ui::Fill(look::kBarWidth, look::kCharmPitch, look::kHover);
    g_panel.Children().InsertAtTop(g_highlight);
    g_clockPanel = ui::Compositor().CreateContainerVisual();
    g_clock->Root().Children().InsertAtTop(g_clockPanel);
}

// The bar's visuals for monitor m, still hidden. The charms are drawn again only when the DPI changes.
void Prepare(HMONITOR m) {
    if (!g_bar) Create();
    g_monitor = m;
    g_mon = ui::MonitorOf(m);
    if (g_mon.scale != g_drawnScale) {
        for (int i = 0; i < kCharmCount; ++i) {
            if (g_icons[i]) g_panel.Children().Remove(g_icons[i]);
            if (g_labels[i]) g_panel.Children().Remove(g_labels[i]);
            g_icons[i] = ui::Sprite(look::kBarWidth, look::kCharmIconBox, g_mon.scale, [i](ID2D1DeviceContext* dc) {
                const D2D1_RECT_F box{0, 0, look::kBarWidth, look::kCharmIconBox};
                if (kCharmActions[i] == Action::Start) ui::StartLogo(dc, box, look::kCharmIcon, look::kText);
                else ui::Glyph(dc, kCharmActions[i] == Action::Search ? glyph::kSearch : glyph::kSettings,
                               look::kCharmIcon, box, look::kText);
            });
            g_labels[i] = ui::Sprite(look::kBarWidth, look::kCharmLabelBox, g_mon.scale, [i](ID2D1DeviceContext* dc) {
                ui::Text(dc, kCharmNames[i], look::kCharmLabel, DWRITE_FONT_WEIGHT_NORMAL,
                         {0, 0, look::kBarWidth, look::kCharmLabelBox}, look::kText, DWRITE_TEXT_ALIGNMENT_CENTER);
            });
            g_panel.Children().InsertAtTop(g_icons[i]);
            g_panel.Children().InsertAtTop(g_labels[i]);
        }
        g_drawnScale = g_mon.scale;
    }
    for (int i = 0; i < kCharmCount; ++i) {
        const float center = CharmCenterY(i, g_mon.h, look::kCharmPitch);
        g_icons[i].Offset({0, ui::Snap(center + look::kCharmIconTop, g_mon.scale), 0});
        g_labels[i].Offset({0, ui::Snap(center + look::kCharmLabelTop, g_mon.scale), 0});
    }
    g_background.Size({look::kBarWidth, g_mon.h});
    g_focus = g_hover = g_pressed = -1;
    SetHighlight();
}

// The clock box as of now, at the bottom-left of g_monitor, still hidden.
void PrepareClock() {
    g_clockPanel.Children().RemoveAll();
    const std::wstring time = TimeText(), day = DayText(), date = DateText();
    const Network net = GetNetwork();
    const Battery battery = GetBattery();
    const float timeW = ui::TextWidth(time, look::kClockTime, DWRITE_FONT_WEIGHT_LIGHT);
    const float dateW = std::max(ui::TextWidth(day, look::kClockDate, DWRITE_FONT_WEIGHT_LIGHT),
                                 ui::TextWidth(date, look::kClockDate, DWRITE_FONT_WEIGHT_LIGHT));
    const float pad = look::kClockPadX, gap = look::kClockGap, h = look::kClockHeight, icon = look::kClockIcon;
    const float w = pad + icon + gap + timeW + gap + dateW + pad;
    // ponytail: drawn when the bar opens, not ticking while it's open (that's seconds)
    const wuc::SpriteVisual box = ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w, h}, look::kClockColor);
        float x = pad;
        ui::Glyph(dc, net.connected && !net.wifi ? glyph::kEthernet : glyph::kWifi, icon,
                  {x, h / 2 - 36, x + icon, h / 2 - 4}, net.connected ? look::kText : look::kDimText);
        if (battery.present)
            ui::Glyph(dc, BatteryGlyph(battery.percent), icon, {x, h / 2 + 4, x + icon, h / 2 + 36}, look::kText);
        x += icon + gap;
        ui::Text(dc, time, look::kClockTime, DWRITE_FONT_WEIGHT_LIGHT, {x, 0, x + timeW, h}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        x += timeW + gap;
        ui::Text(dc, day, look::kClockDate, DWRITE_FONT_WEIGHT_LIGHT, {x, 0, x + dateW, h / 2}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_FAR);
        ui::Text(dc, date, look::kClockDate, DWRITE_FONT_WEIGHT_LIGHT, {x, h / 2, x + dateW, h}, look::kText);
    });
    const float left = ui::Snap(look::kClockLeft, g_mon.scale);
    const float top = ui::Snap(g_mon.h - look::kClockBottom - h, g_mon.scale);
    box.Offset({left, top, 0});
    g_clockPanel.Children().InsertAtTop(box);
    g_clock->Place(g_monitor, {left, top, left + box.Size().x, top + box.Size().y});
}

// Win+C: the bar slides in and the clock box fades in; the bar takes the keyboard.
void OpenBar(HMONITOR m) {
    const auto start = Clock::now();
    ui::RememberForeground();
    Prepare(m);
    PrepareClock();
    ++g_generation;
    g_bar->Place(m, {RestX(), 0, g_mon.w, g_mon.h});
    ui::JumpX(g_panel, OutX());
    ui::JumpOpacity(g_clockPanel, 0);
    const bool keyboard = g_bar->Show(true);
    g_clock->Show(false);
    ui::Move(g_panel, L"Offset.X", RestX(), motion::kEdgeUiMs);
    ui::Fade(g_clockPanel, 1, motion::kFadeInMs);
    g_state = State::Open;
    Log("charms: open (keyboard) in %.1f ms%s", MsSince(start), keyboard ? "" : "; Windows refused it the keyboard");
}

void Invoke(int i) {
    Log("charms: %ls", kCharmNames[i]);
    const HMONITOR m = g_monitor;
    if (kCharmActions[i] == Action::Settings) {
        CloseBar(true);
        Do(Action::Settings, m);   // the pane takes over
    } else {
        Do(kCharmActions[i], m);   // while the bar still has the foreground, so the keys reach Windows
        CloseBar(true);
    }
}

bool BarMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_bar || g_state == State::Hidden) return false;
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        if (!GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi)) return false;
        const D2D1_POINT_2F p = g_bar->ToDip(pi.ptPixelLocation);
        const int at = CharmAt(p.y, g_mon.h, look::kCharmPitch);
        if (msg == WM_POINTERDOWN) {
            g_pressed = at;
            g_downX = p.x;
            g_downY = p.y;
        } else if (msg == WM_POINTERUPDATE) {
            g_hover = pi.pointerType == PT_MOUSE ? at : -1;
        } else {
            const int pressed = std::exchange(g_pressed, -1);
            const float dx = p.x - g_downX, dy = p.y - g_downY;
            if (dx > look::kSwipeBackDip && dx > std::abs(dy)) {   // swiped back to the right
                CloseCharms(true);
                ui::RestoreForeground();
                return true;
            }
            if (pressed >= 0 && pressed == at) {
                Invoke(pressed);
                return true;
            }
        }
        SetHighlight();
        return true;
    }
    case WM_POINTERLEAVE:
        g_hover = -1;
        SetHighlight();
        return false;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            CloseCharms(true);
            ui::RestoreForeground();
            return true;
        }
        if (wp == VK_UP) {
            g_focus = g_focus <= 0 ? kCharmCount - 1 : g_focus - 1;
        } else if (wp == VK_DOWN) {
            g_focus = (g_focus + 1) % kCharmCount;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            Invoke(g_focus);
            return true;
        }
        SetHighlight();
        return true;
    case WM_ACTIVATE:   // a tap or click outside made something else active: close, and the tap goes through [U]
        if (LOWORD(wp) == WA_INACTIVE && !ui::IsOurs(reinterpret_cast<HWND>(lp))) CloseCharms(true);
        return false;
    }
    return false;
}
}   // namespace

void CharmsToggle() {
    if (CharmsShowing()) {
        CloseCharms(true);
        ui::RestoreForeground();
    } else {
        OpenBar(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY));
    }
}

void CloseBar(bool animate) {
    if (g_state == State::Hidden) return;
    g_state = State::Hidden;
    const unsigned generation = ++g_generation;
    if (!animate) {
        g_bar->Hide();
        g_clock->Hide();
        return;
    }
    ui::Then(
        [] {
            ui::Move(g_panel, L"Offset.X", OutX(), motion::kEdgeUiMs);
            ui::Fade(g_clockPanel, 0, motion::kFadeOutMs);
        },
        [generation] {
            if (generation != g_generation) return;   // opened again meanwhile
            g_bar->Hide();
            g_clock->Hide();
        });
}

void CloseCharms(bool animate) { CloseBar(animate); }

bool CharmsShowing() { return g_state != State::Hidden; }

void WarmCharms() {
    if (g_state != State::Hidden) return;
    Prepare(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
    PrepareClock();
}
```

- [ ] **Step 8: Wire them into the app**

In `src/app/app.cpp`:

1. Add `#include "charms.h"` and `#include "ui.h"`.
2. In `StartModeUi`, after `StartKeys(g_hwnd);` add `WarmCharms();`. In `StopModeUi`, make `CloseCharms(false);` the first line.
3. Replace the `kKeysMessage` branch in `WndProc` with:

```cpp
    if (msg == kKeysMessage) {
        if (Shortcut(wp) == Shortcut::Charms) CharmsToggle();
        else Log("app: Win+I (the Settings pane arrives in Task 9)");
        return 0;
    }
```

4. In `RunApp`, right after the mutex check (`if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;`), add:

```cpp
    winrt::init_apartment(winrt::apartment_type::single_threaded);   // the compositor needs an STA thread
    EnableMouseInPointer(TRUE);   // mouse input arrives as WM_POINTER*, like touch and pen
```

5. Right after `g_hwnd = CreateWindowExW(...);`, add `ui::Init();`.

Append to `src/app/CMakeLists.txt`:

```cmake
target_sources(metro11 PRIVATE ui.cpp status.cpp actions.cpp charms.cpp)
target_link_libraries(metro11 PRIVATE d3d11 d2d1 dwrite CoreMessaging shcore)
```

- [ ] **Step 9: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it. Ask the user to open Notepad.
3. Ask the user to press Win+C.
   Expected:
   - The black bar slides in from the right edge, full height, with Search, Start (the four-pane logo) and Settings around the middle.
   - The clock box fades in at the bottom-left: time, day, date, a Wi-Fi icon and a battery icon.
   - The log says `charms: open (keyboard) in N ms` with no "refused" note.
4. Ask the user to try these:
   - Up and Down: a light highlight moves between the charms. Then Enter on Search: Windows Search opens, and the bar slides out.
   - Win+C, then click Start: Windows' Start opens.
   - Win+C, then Esc: the bar closes, and typing goes into Notepad again without clicking.
   - Win+C, then click inside Notepad's text: the bar closes, and the caret lands where the click was.
   - Win+C twice: open, then closed.
   - Win+C, then a finger tap on Search: Windows Search opens.
   - Win+C, then drag the bar to the right with a finger: it closes.
   - Win+C, then tap Settings: the bar closes, and the log says `actions: the Settings pane arrives in Task 9`.
5. Ask the user whether the bar and the clock box look like Windows 8.1 and what looks off. Record the answer in the ledger. Sizes that are clearly wrong can be fixed in `look.h` now; the frame-by-frame match is Plan 6.
6. Ask the user to choose tray > "Quit".

If Esc does nothing in item 4 and the log says Windows refused the keyboard, stop and report: the activation workaround failed on this build.

- [ ] **Step 10: Commit**

```bash
git add src/app src/core/charms_layout.h src/core/charms_layout.cpp src/core/charms_layout_test.cpp src/core/CMakeLists.txt
git commit -m "feat: draw the charms bar and clock box with composition; open them with Win+C"
```

---
### Task 7: Touch: the right-edge strips pull in the bar

**Files:**
- Create: `src/app/edges.h`, `src/app/edges.cpp`
- Modify: `src/app/charms.h`, `src/app/charms.cpp`, `src/app/ui.h`, `src/app/ui.cpp`, `src/app/app.cpp`, `src/app/CMakeLists.txt`

**Interfaces:**
- Consumes:
  - `EdgeSwipe`, `StripRect`, `InwardDip`, `StripShouldReturn`, `kRightStripDip` (Task 3).
  - `RealWindowsSettings().readEdgeSwipes` (Plan 2).
  - The charms (Task 6); `StartModeUi`/`StopModeUi` (Task 5).
- Produces:

```cpp
inline constexpr UINT kEdgesRefreshMessage = WM_APP + 3;   // edges.h
void StartEdges(HWND app);
void StopEdges();
void RefreshEdges();
void PollEdges(POINT cursor);
void OnRawTouch();
void RaiseEdges();
bool CharmsSwipeBegin(HMONITOR monitor);      // charms.h
void CharmsSwipeTrack(float fingerXDip);
void CharmsSwipeEnd(SwipeResult result);
bool ui::CursorSuppressed();                  // ui.h
```

- In `app.cpp`: `kPollTimer`, a 50 ms timer while the mode is on. Task 8 polls the corners from it too.

This is Plan 1's prototype rebuilt for real, from its findings:
- **Strips.** Invisible (alpha 1, not 0, which would let touch through), topmost and never activated. One strip per touch display, along its right edge, 6 DIP wide.
- **Mouse pass-through.** A mouse, touchpad or hovering-pen move over a strip turns it click-through (`WS_EX_TRANSPARENT`).
  - It comes back when the cursor is more than 16 DIP away (the poll).
  - Or when the touchscreen reports any contact (Raw Input sink, the C7 fix). That touch still goes to the app; the next one is ours.
- **Display changes** are handled in one place, `RefreshEdges`, which rebuilds the strips.
- **Strips stay on top** of our own windows and of any newly activated topmost window.
- **No strip while Windows' own right swipe is on** (read live). Otherwise the two would fight, for example after the user turns Windows' swipes back on in Settings.

- [ ] **Step 1: Write `src/app/edges.h` and `src/app/edges.cpp`**

`src/app/edges.h`:

```cpp
#pragma once
#include <windows.h>

inline constexpr UINT kEdgesRefreshMessage = WM_APP + 3;   // a strip asks the app's window for RefreshEdges

// Right-edge touch strips (spec 9.3) while the mode is on: one per touch display, only while Windows' own right swipe
// is off. Mouse, touchpad and pen pass through. UI thread only.
void StartEdges(HWND app);
void StopEdges();
void RefreshEdges();            // displays, DPI, touch devices or Windows' edge swipes changed
void PollEdges(POINT cursor);   // every ~50 ms: a click-through strip comes back once the cursor is 16 DIP away
void OnRawTouch();              // WM_INPUT from the touchscreen: touch is in use, so the strips catch it again
void RaiseEdges();              // above our own windows and any other topmost window
```

`src/app/edges.cpp`:

```cpp
#include "edges.h"
#include <shellscalingapi.h>
#include <hidusage.h>
#include <vector>
#include "charms.h"
#include "edge_geometry.h"
#include "files.h"
#include "mode.h"
#include "ui.h"

namespace {
struct Strip {
    HWND hwnd = nullptr;
    HMONITOR monitor = nullptr;
    RECT monitorRect{}, rect{};
    UINT dpi = 96;
    bool passthrough = false;
};
std::vector<Strip> g_strips;
HWND g_app = nullptr;
HWINEVENTHOOK g_foregroundHook = nullptr;

struct Gesture {   // the one touch swipe in progress; strip < 0 when there is none
    int strip = -1;
    UINT32 id = 0;
    EdgeSwipe swipe;
    float lastDip = 0;
    uint64_t lastMs = 0;
    bool begun = false, charms = false;   // it engaged; the charms took it
} g_gesture;

constexpr wchar_t kStripClass[] = L"metro11-strip";

void SetPassthrough(Strip& s, bool on) {
    if (s.passthrough == on) return;
    s.passthrough = on;
    const LONG_PTR ex = GetWindowLongPtrW(s.hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(s.hwnd, GWL_EXSTYLE, on ? ex | WS_EX_TRANSPARENT : ex & ~LONG_PTR(WS_EX_TRANSPARENT));
}

void EndGesture(SwipeResult r) {
    if (g_gesture.charms) CharmsSwipeEnd(r);
    g_gesture = Gesture{};
}

void OnPointer(Strip& s, UINT msg, WPARAM wp) {
    Gesture& g = g_gesture;
    const int index = int(&s - g_strips.data());
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const bool mine = g.strip == index && g.id == id;
    if (mine && info) {
        g.lastDip = InwardDip(Edge::Right, s.monitorRect, s.dpi, pi.ptPixelLocation);
        g.lastMs = pi.dwTime;
    }
    switch (msg) {
    case WM_POINTERDOWN:
        if (!info) return;
        if (pi.pointerType == PT_TOUCH && g.strip < 0) {
            g.strip = index;
            g.id = id;
            g.lastDip = InwardDip(Edge::Right, s.monitorRect, s.dpi, pi.ptPixelLocation);
            g.lastMs = pi.dwTime;
            g.swipe.Down(g.lastDip, g.lastMs);
        } else if (pi.pointerType != PT_TOUCH) {
            SetPassthrough(s, true);   // a mouse or pen press that beat the switch to click-through
        }
        return;
    case WM_POINTERUPDATE:
        if (mine && info) {
            g.swipe.Move(g.lastDip, g.lastMs);
            if (g.swipe.Engaged() && !g.begun) {
                g.begun = true;
                g.charms = CharmsSwipeBegin(s.monitor);
            }
            if (g.charms) CharmsSwipeTrack(float(pi.ptPixelLocation.x - s.monitorRect.left) * 96.0f / float(s.dpi));
        } else if (info && pi.pointerType != PT_TOUCH && !ui::CursorSuppressed()) {
            SetPassthrough(s, true);   // the mouse, touchpad or a hovering pen: let its clicks through
        }
        return;
    default:   // WM_POINTERUP, WM_POINTERCAPTURECHANGED
        if (mine) EndGesture(g.swipe.Up(g.lastDip, g.lastMs));
    }
}

LRESULT CALLBACK StripProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Strip* s = nullptr;
    for (Strip& t : g_strips)
        if (t.hwnd == hwnd) s = &t;
    if (!s) return DefWindowProcW(hwnd, msg, wp, lp);   // messages during CreateWindowEx
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        OnPointer(*s, msg, wp);
        return 0;   // handled, so Windows doesn't turn it into mouse input
    case WM_POINTERACTIVATE:
        return PA_NOACTIVATE;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_DPICHANGED:
        PostMessageW(g_app, kEdgesRefreshMessage, 0, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void DestroyStrips() {
    if (g_gesture.strip >= 0) EndGesture(SwipeResult::Cancel);
    for (const Strip& s : g_strips) DestroyWindow(s.hwnd);
    g_strips.clear();
}
}   // namespace

void StartEdges(HWND app) {
    if (g_app) return;
    g_app = app;
    static const bool registered = [app] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = StripProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        wc.lpszClassName = kStripClass;
        RegisterPointerDeviceNotifications(app, FALSE);   // WM_POINTERDEVICECHANGE when a touchscreen comes or goes
        return RegisterClassW(&wc) != 0;
    }();
    if (!registered) Log("edges: can't register the strip class");
    const RAWINPUTDEVICE touch{HID_USAGE_PAGE_DIGITIZER, HID_USAGE_DIGITIZER_TOUCH_SCREEN, RIDEV_INPUTSINK, app};
    if (!RegisterRawInputDevices(&touch, 1, sizeof touch)) Log("edges: no raw touch input (error %lu)", GetLastError());
    g_foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                       [](HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) { RaiseEdges(); }, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
    RefreshEdges();
}

void StopEdges() {
    if (!g_app) return;
    DestroyStrips();
    if (g_foregroundHook) UnhookWinEvent(g_foregroundHook);
    g_foregroundHook = nullptr;
    const RAWINPUTDEVICE touch{HID_USAGE_PAGE_DIGITIZER, HID_USAGE_DIGITIZER_TOUCH_SCREEN, RIDEV_REMOVE, nullptr};
    RegisterRawInputDevices(&touch, 1, sizeof touch);
    g_app = nullptr;
}

void RefreshEdges() {
    if (!g_app) return;   // the mode is off
    DestroyStrips();
    const auto live = RealWindowsSettings().readEdgeSwipes();
    if (!live || live->right) {   // ours would fight Windows' own right swipe
        Log("edges: Windows' right-edge swipe is on or unknown, so no strips");
        return;
    }
    UINT32 count = 0;
    GetPointerDevices(&count, nullptr);
    std::vector<POINTER_DEVICE_INFO> devices(count);
    if (count && !GetPointerDevices(&count, devices.data())) count = 0;
    for (UINT32 i = 0; i < count; ++i) {
        const HMONITOR m = devices[i].monitor;
        if (devices[i].pointerDeviceType != POINTER_DEVICE_TYPE_TOUCH || !m) continue;
        bool have = false;
        for (const Strip& s : g_strips) have = have || s.monitor == m;
        if (have) continue;   // two touch devices on one display
        Strip s;
        s.monitor = m;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        s.monitorRect = mi.rcMonitor;
        UINT dpiY = 96;
        GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &s.dpi, &dpiY);
        s.rect = StripRect(Edge::Right, s.monitorRect, s.dpi, kRightStripDip);
        s.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, kStripClass, L"",
                                 WS_POPUP, s.rect.left, s.rect.top, s.rect.right - s.rect.left,
                                 s.rect.bottom - s.rect.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        SetLayeredWindowAttributes(s.hwnd, 0, 1, LWA_ALPHA);   // invisible; alpha 0 would let touch through too
        g_strips.push_back(s);
        ShowWindow(s.hwnd, SW_SHOWNOACTIVATE);
        Log("edges: strip on %ld,%ld-%ld,%ld at %u dpi", s.rect.left, s.rect.top, s.rect.right, s.rect.bottom, s.dpi);
    }
}

void PollEdges(POINT cursor) {
    for (Strip& s : g_strips)
        if (s.passthrough && StripShouldReturn(s.rect, s.dpi, 16.0f, cursor)) SetPassthrough(s, false);
}

void OnRawTouch() {   // this touch already has its target; the next one is ours
    for (Strip& s : g_strips) SetPassthrough(s, false);
}

void RaiseEdges() {
    for (const Strip& s : g_strips)
        SetWindowPos(s.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
```

- [ ] **Step 2: `ui::CursorSuppressed`**

In `src/app/ui.h`, below `RestoreForeground`, add:

```cpp
bool CursorSuppressed();      // Windows hides the cursor while touch or pen is in use
```

In `src/app/ui.cpp`, below `RestoreForeground`'s definition, add:

```cpp
bool CursorSuppressed() {
    CURSORINFO ci{sizeof ci};
    return GetCursorInfo(&ci) && (ci.flags & CURSOR_SUPPRESSED);
}
```

- [ ] **Step 3: The bar follows the finger**

In `src/app/charms.h`, add `#include "edge_swipe.h"` and, below `CharmsToggle`:

```cpp
// Touch, from a right-edge strip: Begin once the swipe engages (false: busy), Track the finger (DIPs from the
// monitor's left), End on release.
bool CharmsSwipeBegin(HMONITOR monitor);
void CharmsSwipeTrack(float fingerXDip);
void CharmsSwipeEnd(SwipeResult result);
```

In `src/app/charms.cpp`:

1. Add `#include "edges.h"`.
2. Change `enum class State { Hidden, Open };` to `enum class State { Hidden, Tracking, Open };`.
3. Replace `OpenBar` with:

```cpp
// The bar (still out at the right) and the clock box (fading in) on monitor m. False: Windows refused the bar
// the keyboard.
bool Appear(HMONITOR m, bool activate) {
    ui::RememberForeground();
    Prepare(m);
    PrepareClock();
    ++g_generation;
    g_bar->Place(m, {RestX(), 0, g_mon.w, g_mon.h});
    ui::JumpX(g_panel, OutX());
    ui::JumpOpacity(g_clockPanel, 0);
    const bool keyboard = g_bar->Show(activate);
    g_clock->Show(false);
    RaiseEdges();   // our strips stay above the bar, for the next swipe (edge-spike findings, problem 7)
    ui::Fade(g_clockPanel, 1, motion::kFadeInMs);
    return keyboard;
}

// Win+C: the bar slides in and takes the keyboard.
void OpenBar(HMONITOR m) {
    const auto start = Clock::now();
    const bool keyboard = Appear(m, true);
    ui::Move(g_panel, L"Offset.X", RestX(), motion::kEdgeUiMs);
    g_state = State::Open;
    Log("charms: open (keyboard) in %.1f ms%s", MsSince(start), keyboard ? "" : "; Windows refused it the keyboard");
}
```

4. In `BarMessage`, change the first line to:

```cpp
    if (!g_bar || g_state == State::Hidden || g_state == State::Tracking) return false;
```

5. After `CharmsToggle`'s definition, add:

```cpp
bool CharmsSwipeBegin(HMONITOR m) {
    if (g_state != State::Hidden) return false;
    const auto start = Clock::now();
    Appear(m, false);
    g_state = State::Tracking;
    Log("charms: swipe in %.1f ms", MsSince(start));
    return true;
}

void CharmsSwipeTrack(float fingerX) {   // the bar's left edge stays under the finger, up to fully in
    if (g_state == State::Tracking) ui::JumpX(g_panel, std::clamp(fingerX, RestX(), OutX()));
}

void CharmsSwipeEnd(SwipeResult result) {
    if (g_state != State::Tracking) return;
    if (result != SwipeResult::Commit) {
        CloseBar(true);
        return;
    }
    g_state = State::Open;
    ui::Move(g_panel, L"Offset.X", RestX(), motion::kEdgeUiMs);
    const bool keyboard = ui::Activate(g_bar->Hwnd());   // our strip had the touch, so Windows lets us
    Log("charms: open (touch)%s", keyboard ? "" : "; Windows refused it the keyboard");
}
```

- [ ] **Step 4: Run the strips with the mode**

In `src/app/app.cpp`:

1. Add `#include "edges.h"`.
2. Below `constexpr UINT kCmdToggleMode = 1, kCmdQuit = 2;` add:

```cpp
constexpr UINT_PTR kPollTimer = 1;   // the cursor poll: click-through strips (and the corners, Task 8)
```

3. Make `StartModeUi` and `StopModeUi`:

```cpp
void StartModeUi() {
    StartMaximizer(g_settings.maximizeExclusions);
    StartKeys(g_hwnd);
    WarmCharms();
    StartEdges(g_hwnd);
    SetTimer(g_hwnd, kPollTimer, 50, nullptr);   // ponytail: a 20 Hz poll; event-driven if battery life suffers
}

void StopModeUi() {
    CloseCharms(false);
    KillTimer(g_hwnd, kPollTimer);
    StopEdges();
    StopKeys();
    StopMaximizer();
}
```

4. In `WndProc`, above `if (msg == WM_CLOSE)`, add:

```cpp
    switch (msg) {
    case WM_TIMER:
        if (wp == kPollTimer) {
            POINT cursor;
            if (GetCursorPos(&cursor)) PollEdges(cursor);
        }
        return 0;
    case WM_INPUT:   // a touchscreen contact, from the raw-input sink edges.cpp registered
        OnRawTouch();
        break;       // DefWindowProc frees the input
    case WM_DISPLAYCHANGE:   // a monitor came, went, rotated or changed resolution
        CloseCharms(false);
        RefreshEdges();
        return 0;
    case WM_SETTINGCHANGE:
        if (wp == 0x93) RefreshEdges();   // SPI 0x93 (touch settings): Windows' edge swipes may have changed
        break;
    case WM_POINTERDEVICECHANGE:
    case kEdgesRefreshMessage:
        RefreshEdges();
        return 0;
    }
```

Append to `src/app/CMakeLists.txt`:

```cmake
target_sources(metro11 PRIVATE edges.cpp)
```

- [ ] **Step 5: Build, then check on the device**

These are Plan 1's checks C1–C10 (`docs/prototypes/edge-spike-findings.md`), now with the real bar and the 6 DIP strip.

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it.
   Expected: the log has an `edges: strip on 1912,0-1920,1200 at 120 dpi` line (the numbers follow the screen).
3. Ask the user to try these. After each, the bar is closed with Esc or a tap outside.
   - Swipe in slowly from the right bezel and let go after about a thumb's length: the bar follows the finger, the clock box fades in, and the bar stays open.
   - Swipe in a little and back to the edge: the bar follows, then slides back out.
   - A short, quick flick: the bar opens.
   - In maximized Edge, right-edge swipes never navigate back, move a tab or scroll (C2).
   - Does the bar follow smoothly, with no lag the user can see (C3)?
   - In maximized Notepad with a long text, drag the vertical scrollbar's thumb by touch, in the middle of its width (C4). It moves.
   - With the touchpad (C5):
     - Click the scrollbar's down arrow on the rightmost pixel column.
     - Click the close button in the very corner of a maximized window (save nothing).
     - Both work.
   - Park the mouse on the right edge, then swipe in twice by touch (C7). The second swipe opens the bar.
   - Over a maximized Terminal run as administrator (C8), the swipe opens the bar.
   - Over a full-screen video and over Edge in full screen (F11) (C9), the swipe opens the bar.
   - Rotate to portrait, swipe, rotate back, swipe (C10). The swipes work both ways, and the log has a new `edges: strip on` line after each turn.
4. Check the log.
   Expected:
   - `charms: swipe in N ms` lines; ask the user if any swipe felt slow to start.
   - `charms: open (touch)` without "refused".
5. Ask the user to choose tray > "Quit".

- [ ] **Step 6: Commit**

```bash
git add src/app
git commit -m "feat: pull in the charms with a right-edge touch swipe"
```

---
### Task 8: Mouse, touchpad and pen: the right corners

**Files:**
- Create: `src/app/corners.h`, `src/app/corners.cpp`
- Modify: `src/app/charms.h`, `src/app/charms.cpp`, `src/app/edges.h`, `src/app/edges.cpp`, `src/app/app.cpp`, `src/app/CMakeLists.txt`

**Interfaces:**
- Consumes:
  - `HotCorner` (Task 4).
  - `kPollTimer` and `OnRawTouch` (Task 7).
  - The charms (Tasks 6–7).
- Produces:

```cpp
void PollCorners(POINT cursor);   // corners.h
void ResetCorners();
bool CharmsHint(HMONITOR monitor);   // charms.h
void CharmsMouseOpen();
void CharmsMouseLeave();
bool TouchedLately();   // edges.h: a touchscreen contact within the last half second
```

How the corners work, as in Windows 8.1:
- Reaching a right corner shows only the charm icons: the hint.
- Sliding along the edge from there turns it into the black bar with labels, and shows the clock box.
- Moving off the bar's column hides it.

The hint's window covers only the charms' column in the middle of the edge, never the corners. So the close button in a maximized app's top-right corner stays clickable even while the hint shows.

A touch also moves the cursor. Corner samples within half a second of a touchscreen contact are ignored, so touch never triggers the corners while a hovering pen still does. (Windows hides the cursor for touch and pen alike, so the cursor's hidden flag can't tell them apart.)

- [ ] **Step 1: Remember the last touch**

In `src/app/edges.h`, below `OnRawTouch`, add:

```cpp
bool TouchedLately();           // a touchscreen contact within the last half second
```

In `src/app/edges.cpp`:

1. Below `HWINEVENTHOOK g_foregroundHook = nullptr;` add `uint64_t g_lastTouchMs = 0;`.
2. In `OnRawTouch`, add `g_lastTouchMs = GetTickCount64();` as the first line.
3. At the end of the file, add:

```cpp
bool TouchedLately() { return GetTickCount64() - g_lastTouchMs < 500; }
```

- [ ] **Step 2: Write `src/app/corners.h` and `src/app/corners.cpp`**

`src/app/corners.h`:

```cpp
#pragma once
#include <windows.h>

// The right hot corners (spec 9.3) for the mouse, touchpad and pen, while the mode is on. UI thread only.
void PollCorners(POINT cursor);   // every ~50 ms
void ResetCorners();              // the charms opened or closed some other way
```

`src/app/corners.cpp`:

```cpp
#include "corners.h"
#include <shellscalingapi.h>
#include "charms.h"
#include "edges.h"
#include "hot_corner.h"
#include "look.h"

namespace {
HotCorner g_corner{CornerParams{8, 24, 8, look::kBarWidth}};
HMONITOR g_monitor = nullptr;
}   // namespace

void PollCorners(POINT c) {
    if (TouchedLately()) return;   // a touch moved the cursor: corners are for pointing, not touch [C]
    const HMONITOR m = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
    if (m != g_monitor) {   // the cursor went to another monitor
        if (g_corner.Active()) CharmsMouseLeave();
        g_corner.Reset();
        g_monitor = m;
    }
    MONITORINFO mi{sizeof mi};
    UINT dpiX = 96, dpiY = 96;
    if (!GetMonitorInfoW(m, &mi) || FAILED(GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) return;
    const float scale = float(dpiX) / 96.0f;
    const RECT& r = mi.rcMonitor;
    const bool outer = !MonitorFromPoint({r.right, c.y}, MONITOR_DEFAULTTONULL);   // no monitor beyond this edge
    switch (g_corner.Update(float(r.right - 1 - c.x) / scale, float(c.y - r.top) / scale,
                            float(r.bottom - r.top) / scale, outer)) {
    case CornerEvent::Hint:
        if (!CharmsHint(m)) g_corner.Reset();   // already open some other way
        break;
    case CornerEvent::Open:
        CharmsMouseOpen();
        break;
    case CornerEvent::Hide:
        CharmsMouseLeave();
        break;
    case CornerEvent::None:
        break;
    }
}

void ResetCorners() { g_corner.Reset(); }
```

- [ ] **Step 3: The hint in the charms**

In `src/app/charms.h`, below the touch functions, add:

```cpp
// Mouse, touchpad and pen, from a right corner: the hint (false: busy), then the bar, or gone when the mouse leaves.
bool CharmsHint(HMONITOR monitor);
void CharmsMouseOpen();
void CharmsMouseLeave();
```

In `src/app/charms.cpp`:

1. Add `#include "corners.h"`.
2. Change the state enum to `enum class State { Hidden, Hint, Tracking, Open };`.
3. Below `State g_state = State::Hidden;` add:

```cpp
bool g_byMouse = false;   // opened from a corner: closes when the mouse leaves it
```

4. Above `bool BarMessage(...);` (the declaration), add:

```cpp
void Solid(float opacity) {   // the bar's black and its labels: 0 for the mouse hint, which shows only the icons
    ui::JumpOpacity(g_background, opacity);
    for (const auto& label : g_labels) ui::JumpOpacity(label, opacity);
}
```

5. In `Appear`, right after `ui::JumpX(g_panel, OutX());`, add:

```cpp
    ui::JumpOpacity(g_panel, 1);
    Solid(1);
    g_byMouse = false;
```

6. In `CloseBar`, right after `g_state = State::Hidden;`, add:

```cpp
    g_byMouse = false;
    ResetCorners();   // a cursor resting in the corner doesn't reopen what just closed
```

7. After `CharmsSwipeEnd`'s definition, add:

```cpp
bool CharmsHint(HMONITOR m) {
    if (g_state != State::Hidden) return false;
    Prepare(m);
    ++g_generation;
    const float top = CharmCenterY(0, g_mon.h, look::kCharmPitch) - look::kCharmPitch / 2;
    const float bottom = CharmCenterY(kCharmCount - 1, g_mon.h, look::kCharmPitch) + look::kCharmPitch / 2;
    g_bar->Place(m, {RestX(), top, g_mon.w, bottom});   // only the charms' column: the corners stay clickable [C]
    g_byMouse = true;
    ui::JumpX(g_panel, RestX() + motion::kEdgeUiDip);
    ui::JumpOpacity(g_panel, 0);
    Solid(0);
    g_bar->Show(false);
    RaiseEdges();
    ui::Move(g_panel, L"Offset.X", RestX(), motion::kEdgeUiMs);
    ui::Fade(g_panel, 1, motion::kFadeInMs);
    g_state = State::Hint;
    Log("charms: hint");
    return true;
}

void CharmsMouseOpen() {
    if (g_state != State::Hint) return;
    PrepareClock();
    g_bar->Place(g_monitor, {RestX(), 0, g_mon.w, g_mon.h});
    ui::Fade(g_background, 1, motion::kFadeInMs);
    for (const auto& label : g_labels) ui::Fade(label, 1, motion::kFadeInMs);
    ui::JumpOpacity(g_clockPanel, 0);
    g_clock->Show(false);
    ui::Fade(g_clockPanel, 1, motion::kFadeInMs);
    g_state = State::Open;
    Log("charms: open (mouse)");
}

void CharmsMouseLeave() {
    if (g_byMouse && g_state != State::Hidden) CloseBar(true);
}
```

- [ ] **Step 4: Poll the corners**

In `src/app/app.cpp`, add `#include "corners.h"`, and in the `WM_TIMER` case replace `if (GetCursorPos(&cursor)) PollEdges(cursor);` with:

```cpp
            if (GetCursorPos(&cursor)) {   // fails on the secure desktop (UAC, Ctrl+Alt+Del)
                PollEdges(cursor);
                PollCorners(cursor);
            }
```

Change `kPollTimer`'s comment to `// the cursor poll: click-through strips and the corners`.

Append to `src/app/CMakeLists.txt`:

```cmake
target_sources(metro11 PRIVATE corners.cpp)
```

- [ ] **Step 5: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it.
3. Ask the user to try these with the touchpad or a mouse:
   - Move to the top-right corner and stop: the three charm icons appear in the middle of the right edge, with no black bar and no labels.
   - From there, slide down along the edge: the bar turns black with labels, and the clock box appears.
   - Move left off the bar: it slides away.
   - The bottom-right corner, then slide up: the same.
   - A corner, then straight back left into the app: the icons go away.
   - Open a blank Notepad, maximize it, move to its very top-right corner pixel and click: Notepad closes, hint or not.
   - A corner, slide, then click Search: Windows Search opens.
4. Ask the user to tap the top-right corner area of the desktop by touch (with no app there), and then swipe from the right edge.
   Expected: the tap shows no hint; the swipe still opens the bar.
5. Check the log.
   Expected: `charms: hint` and `charms: open (mouse)` lines from item 3; none from the tap in item 4.
6. Ask the user to choose tray > "Quit".

- [ ] **Step 6: Commit**

```bash
git add src/app
git commit -m "feat: show the charms hint and bar from the right corners"
```

---
### Task 9: The Settings pane and About (Settings charm, Win+I)

**Files:**
- Create: `src/app/pane.h`, `src/app/pane.cpp`
- Modify: `src/app/actions.h`, `src/app/actions.cpp`, `src/app/status.h`, `src/app/status.cpp`, `src/app/look.h`, `src/app/ui.h`, `src/app/ui.cpp`, `src/app/charms.cpp`, `src/app/app.cpp`, `src/app/CMakeLists.txt`, `CMakeLists.txt`

**Interfaces:**
- Consumes:
  - `SetMode` (Task 2).
  - `ui::*`, the charms and `Do` (Task 6).
  - `RaiseEdges` (Task 7).
- Produces:

```cpp
enum class Page { Settings, About };   // pane.h
void OpenPane(HMONITOR monitor, Page page);
void ClosePane(bool animate);
bool PaneOpen();
enum class Action { Search, Start, Settings, About, WiFi, Volume, Screen, Notifications, Power, Keyboard, PcSettings, ExitMode };
struct Volume { int percent = 0; bool muted = false; };   // status.h
std::optional<Volume> GetVolume();
std::wstring InputLanguage(HWND window);
HWND ui::PreviousForeground();
```

- `METRO11_VERSION`: the project version from CMake, `"0.3.0"` for now; Plan 6 sets release versions.

The pane follows spec 9.4 and the charms mockup:
- **Header:** title "Settings", subtitle "Windows 8 mode".
- **Items:** "Exit Windows 8 mode" and "About". Personalize comes with Start in Plan 4 [U].
- **Six quick buttons,** each with its value under the icon, then "Change PC settings".
- **About** (its own page, with a back arrow): the version, a link to the releases page, and the WinJS credit.

Every button goes through `Do`. Windows' panels open as the probes found:
- Wi-Fi: `ms-availablenetworks:`.
- Volume and Screen: Win+A (Quick Settings).
- Notifications: `ms-actioncenter:`.
- Keyboard: Win+Space [U].
- Change PC settings: `ms-settings:`.

Keys are sent while our pane still has the foreground, so they reach Windows even when an elevated app was active.

- [ ] **Step 1: Values and look**

In `src/app/status.h`, add `#include <optional>` and `#include <windows.h>`, and at the end:

```cpp
struct Volume {
    int percent = 0;
    bool muted = false;
};
std::optional<Volume> GetVolume();          // the default output; nullopt if there is none
std::wstring InputLanguage(HWND window);    // "ENG": the keyboard language of window's thread, as Windows 8 showed it
```

In `src/app/status.cpp`, add these includes:

```cpp
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <cmath>
#include <cwctype>
```

and at the end:

```cpp
std::optional<Volume> GetVolume() {
    winrt::com_ptr<IMMDeviceEnumerator> devices;
    winrt::com_ptr<IMMDevice> speakers;
    winrt::com_ptr<IAudioEndpointVolume> volume;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(devices.put()))) ||
        FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, speakers.put())) ||
        FAILED(speakers->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, volume.put_void())))
        return std::nullopt;
    float level = 0;
    BOOL muted = FALSE;
    volume->GetMasterVolumeLevelScalar(&level);
    volume->GetMute(&muted);
    return Volume{int(std::lround(level * 100)), muted != FALSE};
}

std::wstring InputLanguage(HWND window) {
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(window, nullptr));
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = L"", iso[16] = L"";
    if (!LCIDToLocaleName(MAKELCID(LOWORD(reinterpret_cast<UINT_PTR>(layout)), SORT_DEFAULT), locale,
                          LOCALE_NAME_MAX_LENGTH, 0) ||
        !GetLocaleInfoEx(locale, LOCALE_SISO639LANGNAME2, iso, 16))
        return L"";
    std::wstring s = iso;
    for (wchar_t& c : s) c = wchar_t(std::towupper(c));
    return s;   // "eng" becomes "ENG"
}
```

In `src/app/look.h`, add inside `namespace look`, after the clock box:

```cpp
// Settings pane: at the right edge, full height.
inline constexpr float kPaneWidth = 346, kPanePad = 32, kPaneTop = 32, kPaneBottom = 32;
inline constexpr float kPaneTitle = 26.67f, kPaneSubtitle = 14.67f, kPaneItem = 18.67f, kPaneSmall = 12;
inline constexpr float kPaneItemHeight = 40;
inline constexpr float kQuickHeight = 72, kQuickGap = 6, kQuickIcon = 24, kQuickValue = 12;
inline constexpr uint32_t kPaneColor = 0xFF1D1D1D, kQuickColor = 0xFF2E2E2E;
```

and inside `namespace glyph`:

```cpp
inline constexpr wchar_t kVolume = 0xE767, kMute = 0xE74F, kBrightness = 0xE706, kNotifications = 0xE91C;
inline constexpr wchar_t kPower = 0xE7E8, kKeyboard = 0xE765, kBack = 0xE72B;
```

In `src/app/ui.h`, below `RestoreForeground`, add `HWND PreviousForeground();   // the window RememberForeground kept`. In `src/app/ui.cpp`, below `RestoreForeground`'s definition, add:

```cpp
HWND PreviousForeground() { return g_previous; }
```

- [ ] **Step 2: Every action in one place**

Replace `enum class Action { Search, Start, Settings };` in `src/app/actions.h` with:

```cpp
enum class Action { Search, Start, Settings, About, WiFi, Volume, Screen, Notifications, Power, Keyboard, PcSettings, ExitMode };
```

In `src/app/actions.cpp`:

1. Add `#include <shellapi.h>`, `#include "app.h"`, `#include "charms.h"` and `#include "pane.h"`.
2. Inside the anonymous namespace, after `SendKeys`, add:

```cpp
void OpenUri(const wchar_t* uri) {
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        Log("actions: can't open %ls", uri);
}

constexpr const char* kNames[] = {"Search", "Start", "Settings", "About", "Wi-Fi", "Volume",
                                  "Screen", "Notifications", "Power", "Keyboard", "PC settings", "Exit mode"};
```

3. Replace `Do` with:

```cpp
void Do(Action action, HMONITOR monitor) {
    Log("action: %s", kNames[int(action)]);
    switch (action) {
    case Action::Search:
        SendKeys({VK_LWIN, 'S'});   // Windows Search [U]
        break;
    case Action::Start:
        SendKeys({VK_LWIN});   // Windows' own Start, until ours (Plan 4)
        break;
    case Action::Settings:
        OpenPane(monitor, Page::Settings);
        break;
    case Action::About:
        OpenPane(monitor, Page::About);
        break;
    case Action::WiFi:   // Windows' network list [U/P]
        OpenUri(L"ms-availablenetworks:");
        CloseCharms(true);
        break;
    case Action::Volume:   // Quick Settings [P]
    case Action::Screen:
        SendKeys({VK_LWIN, 'A'});
        CloseCharms(true);
        break;
    case Action::Notifications:   // Notification Center [P]
        OpenUri(L"ms-actioncenter:");
        CloseCharms(true);
        break;
    case Action::Power:
        Log("actions: the Power menu arrives in Task 10");
        break;
    case Action::Keyboard:   // Windows' own switcher; it moves to the next keyboard at once [U]
        SendKeys({VK_LWIN, VK_SPACE});
        CloseCharms(true);
        break;
    case Action::PcSettings:   // the Settings app [P]
        OpenUri(L"ms-settings:");
        CloseCharms(true);
        break;
    case Action::ExitMode:
        SetMode(false);   // closes everything of ours too
        break;
    }
}
```

- [ ] **Step 3: Write `src/app/pane.h` and `src/app/pane.cpp`**

`src/app/pane.h`:

```cpp
#pragma once
#include <windows.h>

enum class Page { Settings, About };

// The Settings charm's pane (spec 9.4) and its About page, at the right edge of `monitor`. UI thread only.
void OpenPane(HMONITOR monitor, Page page);
void ClosePane(bool animate);
bool PaneOpen();
```

`src/app/pane.cpp`:

```cpp
#include "pane.h"
#include <shellapi.h>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "actions.h"
#include "charms.h"
#include "edges.h"
#include "files.h"
#include "look.h"
#include "motion.h"
#include "status.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr wchar_t kReleases[] = L"https://github.com/ptrkhh/metro11/releases";

struct Item {   // something to tap, click or reach with the keyboard
    D2D1_RECT_F rect;   // DIPs from the pane's top-left
    std::function<void()> invoke;
    wuc::SpriteVisual visual{nullptr};
};

std::unique_ptr<ui::Layer> g_layer;
wuc::ContainerVisual g_panel{nullptr};   // the pane's content; its Offset.x slides it in and out
wuc::SpriteVisual g_highlight{nullptr};
std::vector<Item> g_items;
Page g_page = Page::Settings;
bool g_open = false;
HMONITOR g_monitor = nullptr;
ui::Monitor g_mon{};
int g_focus = -1, g_hover = -1, g_pressed = -1;   // an item, or -1
float g_downX = 0, g_downY = 0;
unsigned g_generation = 0;   // so an old close animation can't hide a newer opening

float PanelX() { return g_mon.w - look::kPaneWidth; }

void SetHighlight() {
    const int i = g_pressed >= 0 ? g_pressed : g_hover >= 0 ? g_hover : g_focus;
    g_highlight.IsVisible(i >= 0);
    if (i < 0) return;
    const D2D1_RECT_F& r = g_items[size_t(i)].rect;
    g_highlight.Offset({r.left, ui::Snap(r.top, g_mon.scale), 0});
    g_highlight.Size({r.right - r.left, r.bottom - r.top});
    g_highlight.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(i == g_pressed ? look::kPressed : look::kHover));
}

void AddText(const std::wstring& text, float size, DWRITE_FONT_WEIGHT weight, uint32_t argb, D2D1_RECT_F r) {
    const float w = r.right - r.left, h = r.bottom - r.top;
    const wuc::SpriteVisual v = ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::Text(dc, text, size, weight, {0, 0, w, h}, argb, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
    v.Offset({r.left, ui::Snap(r.top, g_mon.scale), 0});
    g_panel.Children().InsertAtTop(v);
}

void AddItem(D2D1_RECT_F r, std::function<void()> invoke, const ui::DrawFn& draw) {
    const wuc::SpriteVisual v = ui::Sprite(r.right - r.left, r.bottom - r.top, g_mon.scale, draw);
    v.Offset({r.left, ui::Snap(r.top, g_mon.scale), 0});
    g_panel.Children().InsertAtTop(v);
    g_items.push_back({r, std::move(invoke), v});
}

// A line of text across the pane that does something, like Windows 8.1's "Control Panel" or "PC info".
void AddLink(float y, const std::wstring& text, float size, std::function<void()> invoke) {
    const float left = look::kPanePad - 8, w = look::kPaneWidth - 2 * look::kPanePad + 16, h = look::kPaneItemHeight;
    AddItem({left, y, left + w, y + h}, std::move(invoke), [text, size, w, h](ID2D1DeviceContext* dc) {
        ui::Text(dc, text, size, DWRITE_FONT_WEIGHT_SEMI_LIGHT, {8, 0, w - 8, h}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
}

void BuildSettings() {
    const float pad = look::kPanePad, top = look::kPaneTop, right = look::kPaneWidth - pad;
    const HMONITOR m = g_monitor;
    AddText(L"Settings", look::kPaneTitle, DWRITE_FONT_WEIGHT_LIGHT, look::kText, {pad, top, right, top + 40});
    AddText(L"Windows 8 mode", look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText, {pad, top + 40, right, top + 64});
    AddLink(top + 88, L"Exit Windows 8 mode", look::kPaneItem, [m] { Do(Action::ExitMode, m); });
    AddLink(top + 88 + look::kPaneItemHeight, L"About", look::kPaneItem, [m] { Do(Action::About, m); });

    // Six quick buttons above "Change PC settings", each with its value under the icon.
    const Network net = GetNetwork();
    const auto volume = GetVolume();
    const std::wstring language = InputLanguage(ui::PreviousForeground());
    struct Quick {
        Action action;
        wchar_t icon;
        std::wstring value;
    };
    const Quick quick[] = {
        {Action::WiFi, net.connected && !net.wifi ? glyph::kEthernet : glyph::kWifi, net.connected ? net.name : L"Not connected"},
        {Action::Volume, volume && volume->muted ? glyph::kMute : glyph::kVolume,
         volume ? std::to_wstring(volume->percent) : L"No sound"},
        {Action::Screen, glyph::kBrightness, L"Screen"},
        {Action::Notifications, glyph::kNotifications, L"Notifications"},
        {Action::Power, glyph::kPower, L"Power"},
        {Action::Keyboard, glyph::kKeyboard, language.empty() ? L"Keyboard" : language},
    };
    const float linkTop = g_mon.h - look::kPaneBottom - look::kPaneItemHeight;
    const float qw = (look::kPaneWidth - 2 * pad - 2 * look::kQuickGap) / 3, qh = look::kQuickHeight;
    const float gridTop = linkTop - 16 - 2 * qh - look::kQuickGap;
    for (int i = 0; i < 6; ++i) {
        const float x = pad + float(i % 3) * (qw + look::kQuickGap), y = gridTop + float(i / 3) * (qh + look::kQuickGap);
        const Quick q = quick[i];
        AddItem({x, y, x + qw, y + qh}, [q, m] { Do(q.action, m); }, [q, qw, qh](ID2D1DeviceContext* dc) {
            ui::FillRect(dc, {0, 0, qw, qh}, look::kQuickColor);
            ui::Glyph(dc, q.icon, look::kQuickIcon, {0, 6, qw, 40}, look::kText);
            ui::Text(dc, q.value, look::kQuickValue, DWRITE_FONT_WEIGHT_NORMAL, {4, 44, qw - 4, qh - 6}, look::kText,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        });
    }
    AddLink(linkTop, L"Change PC settings", look::kPaneSubtitle, [m] { Do(Action::PcSettings, m); });
}

void BuildAbout() {
    const float pad = look::kPanePad, top = look::kPaneTop, right = look::kPaneWidth - pad;
    const HMONITOR m = g_monitor;
    AddItem({pad - 12, top, pad + 28, top + 40}, [m] { OpenPane(m, Page::Settings); }, [](ID2D1DeviceContext* dc) {
        ui::Glyph(dc, glyph::kBack, 20, {0, 0, 40, 40}, look::kText);
    });
    AddText(L"About", look::kPaneTitle, DWRITE_FONT_WEIGHT_LIGHT, look::kText, {pad + 36, top, right, top + 40});
    const float y = top + 72;
    AddText(L"metro11 " METRO11_VERSION, look::kPaneItem, DWRITE_FONT_WEIGHT_SEMI_LIGHT, look::kText, {pad, y, right, y + 32});
    AddText(L"Windows 8.1's touch UI on Windows 11.", look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText,
            {pad, y + 32, right, y + 56});
    AddLink(y + 72, L"Releases on GitHub", look::kPaneSubtitle, [] {
        ShellExecuteW(nullptr, L"open", kReleases, nullptr, nullptr, SW_SHOWNORMAL);   // the user's browser
        CloseCharms(true);
    });
    AddText(L"Motion values from WinJS (MIT licence).", look::kPaneSmall, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText,
            {pad, y + 124, right, y + 148});
}

int ItemAt(D2D1_POINT_2F p) {   // p: DIPs from the monitor's top-left
    const float x = p.x - PanelX();
    for (size_t i = 0; i < g_items.size(); ++i) {
        const D2D1_RECT_F& r = g_items[i].rect;
        if (x >= r.left && x < r.right && p.y >= r.top && p.y < r.bottom) return int(i);
    }
    return -1;
}

void Invoke(int i) {
    const auto invoke = g_items[size_t(i)].invoke;   // a copy: invoking may rebuild g_items
    invoke();
}

bool PaneMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_layer || !g_open) return false;
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        if (!GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi)) return false;
        const D2D1_POINT_2F p = g_layer->ToDip(pi.ptPixelLocation);
        const int at = ItemAt(p);
        if (msg == WM_POINTERDOWN) {
            g_pressed = at;
            g_downX = p.x;
            g_downY = p.y;
            if (at >= 0) ui::Press(g_items[size_t(at)].visual, true);
        } else if (msg == WM_POINTERUPDATE) {
            g_hover = pi.pointerType == PT_MOUSE ? at : -1;
        } else {
            const int pressed = std::exchange(g_pressed, -1);
            if (pressed >= 0) ui::Press(g_items[size_t(pressed)].visual, false);
            const float dx = p.x - g_downX, dy = p.y - g_downY;
            if (dx > look::kSwipeBackDip && dx > std::abs(dy)) {   // swiped back to the right
                CloseCharms(true);
                ui::RestoreForeground();
                return true;
            }
            if (pressed >= 0 && pressed == at) {
                Invoke(pressed);
                return true;
            }
        }
        SetHighlight();
        return true;
    }
    case WM_POINTERLEAVE:
        g_hover = -1;
        SetHighlight();
        return false;
    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE || (wp == VK_BACK && g_page == Page::About)) {
            if (g_page == Page::About) {
                OpenPane(g_monitor, Page::Settings);
            } else {
                CloseCharms(true);
                ui::RestoreForeground();
            }
            return true;
        }
        const int n = int(g_items.size());
        if (wp == VK_UP || (wp == VK_TAB && GetKeyState(VK_SHIFT) < 0)) {
            g_focus = g_focus <= 0 ? n - 1 : g_focus - 1;
        } else if (wp == VK_DOWN || wp == VK_TAB) {
            g_focus = (g_focus + 1) % n;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            Invoke(g_focus);
            return true;
        }
        SetHighlight();
        return true;
    }
    case WM_ACTIVATE:   // a tap or click outside made something else active: close, and the tap goes through [U]
        if (LOWORD(wp) == WA_INACTIVE && !ui::IsOurs(reinterpret_cast<HWND>(lp))) CloseCharms(true);
        return false;
    }
    return false;
}
}   // namespace

void OpenPane(HMONITOR m, Page page) {
    CloseBar(true);   // the bar gives way to the pane
    if (!g_open) ui::RememberForeground();
    if (!g_layer) {
        g_layer = std::make_unique<ui::Layer>(0, PaneMessage);
        g_panel = ui::Compositor().CreateContainerVisual();
        g_layer->Root().Children().InsertAtTop(g_panel);
    }
    ++g_generation;
    g_monitor = m;
    g_mon = ui::MonitorOf(m);
    g_page = page;
    g_focus = g_hover = g_pressed = -1;
    g_panel.Children().RemoveAll();
    g_items.clear();
    g_panel.Children().InsertAtTop(ui::Fill(look::kPaneWidth, g_mon.h, look::kPaneColor));
    if (page == Page::Settings) BuildSettings();
    else BuildAbout();
    g_highlight = ui::Fill(1, 1, look::kHover);   // laid over the items
    g_highlight.IsVisible(false);
    g_panel.Children().InsertAtTop(g_highlight);
    g_layer->Place(m, {PanelX(), 0, g_mon.w, g_mon.h});
    ui::JumpX(g_panel, PanelX() + motion::kPanelDip);
    const bool keyboard = g_layer->Show(true);
    RaiseEdges();
    ui::Move(g_panel, L"Offset.X", PanelX(), motion::kPanelMs);
    g_open = true;
    Log("pane: %s%s", page == Page::Settings ? "settings" : "about", keyboard ? "" : "; Windows refused it the keyboard");
}

void ClosePane(bool animate) {
    if (!g_open) return;
    g_open = false;
    const unsigned generation = ++g_generation;
    if (!animate) {
        g_layer->Hide();
        return;
    }
    ui::Then([] { ui::Move(g_panel, L"Offset.X", PanelX() + motion::kPanelDip, motion::kPanelMs); },
             [generation] {
                 if (generation == g_generation) g_layer->Hide();   // not opened again meanwhile
             });
}

bool PaneOpen() { return g_open; }
```

- [ ] **Step 4: Wire it in**

In `src/app/charms.cpp`:
- Add `#include "pane.h"`.
- Replace `CloseCharms` and `CharmsShowing` with:

```cpp
void CloseCharms(bool animate) {
    CloseBar(animate);
    ClosePane(animate);
}

bool CharmsShowing() { return g_state != State::Hidden || PaneOpen(); }
```

In `src/app/app.cpp`, add `#include "actions.h"` and `#include "pane.h"`, and replace the `kKeysMessage` branch with:

```cpp
    if (msg == kKeysMessage) {
        if (Shortcut(wp) == Shortcut::Charms) {
            CharmsToggle();
        } else if (PaneOpen()) {   // Win+I again closes it
            CloseCharms(true);
            ui::RestoreForeground();
        } else {
            Do(Action::Settings, MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY));
        }
        return 0;
    }
```

In `CMakeLists.txt`, change `project(metro11 LANGUAGES CXX)` to `project(metro11 VERSION 0.3.0 LANGUAGES CXX)`.

Append to `src/app/CMakeLists.txt`:

```cmake
target_sources(metro11 PRIVATE pane.cpp)
target_compile_definitions(metro11 PRIVATE METRO11_VERSION="${PROJECT_VERSION}")
```

- [ ] **Step 5: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it.
3. Ask the user to press Win+I.
   Expected:
   - The dark pane slides in from the right, full height.
   - It shows "Settings" and "Windows 8 mode", then "Exit Windows 8 mode" and "About".
   - Then six buttons: the Wi-Fi network's name, the volume number, Screen, Notifications, Power and ENG.
   - "Change PC settings" is at the bottom.
   - The Wi-Fi name and the volume match what Windows shows.
4. Ask the user to try these. Reopen the pane with Win+I after each one that closes it.
   - About: the About page slides in with `metro11 0.3.0`. The back arrow returns to Settings. "Releases on GitHub" opens the browser at the releases page.
   - Wi-Fi: Windows' Wi-Fi list opens, and the pane closes.
   - Volume, then Screen: Quick Settings opens each time.
   - Notifications: Notification Center opens.
   - Keyboard: the pane closes (one keyboard installed, so Win+Space switches nothing).
   - Change PC settings: the Settings app opens.
   - Power: the log says `actions: the Power menu arrives in Task 10`.
   - Keyboard navigation: Down and Tab move the highlight, Enter on About opens it, Esc returns to Settings, and Esc again closes the pane.
   - A finger drag to the right on the pane closes it. A click in Notepad closes it, and the caret moves there.
   - Win+C, then the Settings charm: the bar gives way to the pane.
5. Ask the user to choose "Exit Windows 8 mode" in the pane.
   Expected:
   - The pane closes, and the taskbar stops auto-hiding.
   - `system_check.exe` prints the values from before.
   - `settings.json` has `"mode":false`, and the tray menu offers "Enter Windows 8 mode".
6. Ask the user to choose tray > "Enter Windows 8 mode", then tray > "Quit".

- [ ] **Step 6: Commit**

```bash
git add CMakeLists.txt src/app
git commit -m "feat: add the Settings pane with quick buttons and About"
```

---
### Task 10: The Power menu: Sleep, Shut down, Restart

**Files:**
- Create: `src/app/power.h`, `src/app/power.cpp`
- Modify: `src/app/pane.h`, `src/app/pane.cpp`, `src/app/actions.cpp`, `src/app/look.h`, `src/app/CMakeLists.txt`

**Interfaces:**
- Consumes: the pane (Task 9); `ui::*` (Task 6).
- Produces:

```cpp
void PowerSleep(HWND window);   // power.h
void PowerOff(bool restart);
void OpenPowerMenu();           // pane.h
```

- **Sleep.** On a Modern Standby PC (`SYSTEM_POWER_CAPABILITIES::AoAc`), turning the display off is Windows' own Sleep, standby entry and lock included (probe, 2026-12-11). Other PCs suspend with `SetSuspendState`.
- **Shut down and Restart** use `InitiateShutdown` with `SHUTDOWN_INSTALL_UPDATES` (spec 9.4).
  - Shut down adds `SHUTDOWN_HYBRID` when Fast Startup is on, as Windows' own Shut down does. If Windows rejects that combination, it tries again without it.
  - The shutdown privilege is in every user's token, but disabled until asked for.
- **The menu** is a small white popup above the Power button, as Windows 8.1's popup menus were. It flies in 50 DIP and fades in 83 ms.

- [ ] **Step 1: Write `src/app/power.h` and `src/app/power.cpp`**

`src/app/power.h`:

```cpp
#pragma once
#include <windows.h>

// Windows' own power actions (spec 9.4). Sleep: on a Modern Standby PC, turning the display off is Windows' own
// Sleep, lock included (probe, 2026-12-11); other PCs suspend. `window`: one of ours, to post the display-off to.
void PowerSleep(HWND window);
// Shut down or restart, installing pending updates first, as Windows' own do.
void PowerOff(bool restart);
```

`src/app/power.cpp`:

```cpp
#include "power.h"
#include <powrprof.h>
#include "files.h"

namespace {
bool FastStartup() {   // Windows' own Shut down is then a hybrid shutdown
    DWORD value = 0, size = sizeof value;
    return RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Power",
                        L"HiberbootEnabled", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS &&
           value == 1;
}

void EnableShutdownPrivilege() {   // in every user's token, but disabled until asked for
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) return;
    TOKEN_PRIVILEGES tp{};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    if (LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &tp.Privileges[0].Luid))
        AdjustTokenPrivileges(token, FALSE, &tp, 0, nullptr, nullptr);
    CloseHandle(token);
}
}   // namespace

void PowerSleep(HWND window) {
    SYSTEM_POWER_CAPABILITIES caps{};
    if (GetPwrCapabilities(&caps) && caps.AoAc) {
        Log("power: sleep (display off: Modern Standby)");
        PostMessageW(window, WM_SYSCOMMAND, SC_MONITORPOWER, 2);   // DefWindowProc turns the display off
    } else {
        Log("power: sleep (suspend)");
        SetSuspendState(FALSE, FALSE, FALSE);
    }
}

void PowerOff(bool restart) {
    EnableShutdownPrivilege();
    DWORD flags = SHUTDOWN_INSTALL_UPDATES | (restart ? SHUTDOWN_RESTART : SHUTDOWN_POWEROFF);
    if (!restart && FastStartup()) flags |= SHUTDOWN_HYBRID;
    const DWORD reason = SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_MINOR_OTHER | SHTDN_REASON_FLAG_PLANNED;
    DWORD result = InitiateShutdownW(nullptr, nullptr, 0, flags, reason);
    if (result != ERROR_SUCCESS && (flags & SHUTDOWN_HYBRID))
        result = InitiateShutdownW(nullptr, nullptr, 0, flags & ~DWORD(SHUTDOWN_HYBRID), reason);
    Log("power: %s (flags 0x%lx): %lu", restart ? "restart" : "shut down", flags, result);
}
```

- [ ] **Step 2: The menu in the pane**

In `src/app/look.h`, inside `namespace look`, after the pane's values, add:

```cpp
// Popup menus (Power): white, as Windows 8.1's.
inline constexpr float kMenuWidth = 180, kMenuItemHeight = 40, kMenuPadX = 16, kMenuPadY = 8, kMenuText = 14.67f;
inline constexpr uint32_t kMenuColor = 0xFFFFFFFF, kMenuTextColor = 0xFF000000;
inline constexpr uint32_t kMenuHover = 0x1F000000, kMenuPressed = 0x40000000;   // laid over an item
```

In `src/app/pane.h`, add at the end:

```cpp
// The Power menu (Sleep, Shut down, Restart), above the pane's Power button.
void OpenPowerMenu();
```

In `src/app/pane.cpp`:

1. Add `#include <algorithm>` and `#include "power.h"`.
2. Below `unsigned g_generation = 0; ...` add:

```cpp
D2D1_RECT_F g_powerRect{};   // the Power button, in pane DIPs

std::unique_ptr<ui::Layer> g_menu;
wuc::ContainerVisual g_menuPanel{nullptr};
wuc::SpriteVisual g_menuHighlight{nullptr};
bool g_menuOpen = false;
D2D1_RECT_F g_menuRect{};   // monitor DIPs
int g_menuFocus = -1, g_menuHover = -1, g_menuPressed = -1;
unsigned g_menuGeneration = 0;
constexpr const wchar_t* kPowerNames[] = {L"Sleep", L"Shut down", L"Restart"};   // Windows 8.1's order
```

3. In `BuildSettings`, inside the quick-button loop, right after `const Quick q = quick[i];`, add:

```cpp
        if (q.action == Action::Power) g_powerRect = {x, y, x + qw, y + qh};
```

4. Above `int ItemAt(` add:

```cpp
void CloseMenu(bool animate) {
    if (!g_menuOpen) return;
    g_menuOpen = false;
    const unsigned generation = ++g_menuGeneration;
    if (!animate) {
        g_menu->Hide();
        return;
    }
    ui::Then([] { ui::Fade(g_menuPanel, 0, motion::kPopupFadeMs); },
             [generation] {
                 if (generation == g_menuGeneration) g_menu->Hide();
             });
}

void ChoosePower(int i) {
    Log("pane: %ls", kPowerNames[i]);
    const HWND window = g_layer->Hwnd();
    CloseCharms(false);   // nothing of ours stays on screen
    if (i == 0) PowerSleep(window);
    else PowerOff(i == 2);
}

int MenuItemAt(D2D1_POINT_2F p) {
    if (p.x < g_menuRect.left || p.x >= g_menuRect.right) return -1;
    const float y = p.y - g_menuRect.top - look::kMenuPadY;
    const int i = y < 0 ? -1 : int(y / look::kMenuItemHeight);
    return i < 3 ? i : -1;
}

void SetMenuHighlight() {
    const int i = g_menuPressed >= 0 ? g_menuPressed : g_menuHover >= 0 ? g_menuHover : g_menuFocus;
    g_menuHighlight.IsVisible(i >= 0);
    if (i < 0) return;
    const float top = g_menuRect.top + look::kMenuPadY + float(i) * look::kMenuItemHeight;
    g_menuHighlight.Offset({g_menuRect.left, ui::Snap(top, g_mon.scale), 0});
    g_menuHighlight.Brush().as<wuc::CompositionColorBrush>().Color(
        ui::ColorOf(i == g_menuPressed ? look::kMenuPressed : look::kMenuHover));
}

bool MenuMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_menu || !g_menuOpen) return false;
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        if (!GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi)) return false;
        const int at = MenuItemAt(g_menu->ToDip(pi.ptPixelLocation));
        if (msg == WM_POINTERDOWN) {
            g_menuPressed = at;
        } else if (msg == WM_POINTERUPDATE) {
            g_menuHover = pi.pointerType == PT_MOUSE ? at : -1;
        } else {
            const int pressed = std::exchange(g_menuPressed, -1);
            if (pressed >= 0 && pressed == at) {
                ChoosePower(pressed);
                return true;
            }
        }
        SetMenuHighlight();
        return true;
    }
    case WM_POINTERLEAVE:
        g_menuHover = -1;
        SetMenuHighlight();
        return false;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            CloseMenu(true);
            ui::Activate(g_layer->Hwnd());   // back to the pane
            return true;
        }
        if (wp == VK_UP) {
            g_menuFocus = g_menuFocus <= 0 ? 2 : g_menuFocus - 1;
        } else if (wp == VK_DOWN) {
            g_menuFocus = (g_menuFocus + 1) % 3;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_menuFocus >= 0) {
            ChoosePower(g_menuFocus);
            return true;
        }
        SetMenuHighlight();
        return true;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) {
            if (ui::IsOurs(reinterpret_cast<HWND>(lp))) CloseMenu(true);   // a tap on the pane: just the menu
            else CloseCharms(true);                                         // a tap outside: everything [U]
        }
        return false;
    }
    return false;
}
```

5. In `ClosePane`, make `CloseMenu(animate);` the first line.
6. At the end of the file, add:

```cpp
void OpenPowerMenu() {
    if (!g_open) return;
    if (!g_menu) {
        g_menu = std::make_unique<ui::Layer>(0, MenuMessage);
        g_menuPanel = ui::Compositor().CreateContainerVisual();
        g_menu->Root().Children().InsertAtTop(g_menuPanel);
    }
    ++g_menuGeneration;
    const float w = look::kMenuWidth, h = 2 * look::kMenuPadY + 3 * look::kMenuItemHeight;
    const float x = std::min(PanelX() + g_powerRect.left, g_mon.w - w - 8), y = g_powerRect.top - h - 8;
    g_menuRect = {x, y, x + w, y + h};
    g_menuPanel.Children().RemoveAll();
    const wuc::SpriteVisual body = ui::Sprite(w, h, g_mon.scale, [w, h](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w, h}, look::kMenuColor);
        for (int i = 0; i < 3; ++i) {
            const float top = look::kMenuPadY + float(i) * look::kMenuItemHeight;
            ui::Text(dc, kPowerNames[i], look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL,
                     {look::kMenuPadX, top, w - look::kMenuPadX, top + look::kMenuItemHeight}, look::kMenuTextColor,
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    });
    body.Offset({ui::Snap(x, g_mon.scale), ui::Snap(y, g_mon.scale), 0});
    g_menuPanel.Children().InsertAtTop(body);
    g_menuHighlight = ui::Fill(w, look::kMenuItemHeight, look::kMenuHover);
    g_menuHighlight.IsVisible(false);
    g_menuPanel.Children().InsertAtTop(g_menuHighlight);
    g_menuFocus = g_menuHover = g_menuPressed = -1;
    g_menu->Place(g_monitor, g_menuRect);
    g_menuPanel.StopAnimation(L"Offset.Y");
    g_menuPanel.Offset({0, motion::kPopupDip, 0});   // flies up into place
    ui::JumpOpacity(g_menuPanel, 0);
    g_menu->Show(true);
    RaiseEdges();
    ui::Move(g_menuPanel, L"Offset.Y", 0, motion::kPopupMs);
    ui::Fade(g_menuPanel, 1, motion::kPopupFadeMs);
    g_menuOpen = true;
    Log("pane: power menu");
}
```

In `src/app/actions.cpp`, replace the `Action::Power` case body with:

```cpp
    case Action::Power:   // our own menu [P]
        OpenPowerMenu();
        break;
```

Append to `src/app/CMakeLists.txt`:

```cmake
target_sources(metro11 PRIVATE power.cpp)
target_link_libraries(metro11 PRIVATE powrprof)
```

- [ ] **Step 3: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it.
3. Ask the user to press Win+I and tap Power.
   Expected: a white menu with Sleep, Shut down and Restart flies up above the Power button.
4. Ask the user to try these:
   - Esc: the menu closes, and the pane stays.
   - Power, then a tap on the pane beside the menu: only the menu closes.
   - Power, then a tap in Notepad: everything closes.
   - Power, then Up, Down and Esc with the keyboard: the highlight moves, and Esc closes the menu.
5. Tell the user: choosing Sleep turns the screen off, and the power button wakes it. Ask the user to open the menu, choose Sleep, wait 15 seconds, then wake the PC.
   Expected:
   - The screen goes off.
   - On waking, Windows asks to sign in, as after its own Sleep.
   - The log has `pane: Sleep` and `power: sleep (display off: Modern Standby)`.
   - `Get-WinEvent -FilterHashtable @{LogName='System'; ProviderName='Microsoft-Windows-Kernel-Power'; Id=506,507} -MaxEvents 2` shows the entry with `Reason: SC_MONITORPOWER`, and the exit.
6. Ask the user to choose tray > "Quit".

Shut down and Restart end this session. They are checked last, in Task 11.

- [ ] **Step 4: Commit**

```bash
git add src/app
git commit -m "feat: add the Power menu with Sleep, Shut down and Restart"
```

---
### Task 11: Robustness checklist and device session

**Files:**
- Modify: `docs/checklists/robustness.md`

**Interfaces:**
- Consumes: everything above; `system_check.exe` and the log (Plan 2).
- Produces: the checklist's charms section with dated results, and fresh results for the app-core rows this plan touched.

- [ ] **Step 1: Add the charms rows**

Append to `docs/checklists/robustness.md`:

````markdown
## Charms (plan 3)

Commands as in plan 3's tasks. To suspend or kill the app process, use `Get-CimInstance Win32_Process -Filter "Name='metro11.exe'"` to find the `--app` process. Suspend it with Sysinternals `pssuspend`, or with Resource Monitor (right-click, Suspend process).

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| C1 | Swipe in slowly from the right edge, let go a thumb's length in; then swipe in and back out | The bar follows the finger and the clock box fades in; the first stays open, the second slides back. | |
| C2 | Win+C; Up/Down; Enter on Search. Win+C, Start. Win+C, Settings. | Windows Search; Windows' Start; our Settings pane. | |
| C3 | With the bar, then the pane open: tap or click an app; Esc; a drag to the right | Each closes it; the tapped app gets the tap. | |
| C4 | Win+I; each quick button; About and its back arrow; "Change PC settings" | What plan 3, Task 9 lists. | |
| C5 | Pane > Exit Windows 8 mode | The mode is off: values from before, `"mode":false`, no strips, Win+I opens Windows Settings. | |
| C6 | Mouse or touchpad to a right corner, slide along the edge, move away; click a maximized app's close button in the corner | Hint, bar, gone; the close button works. | |
| C7 | Maximized Notepad with long text: drag its scrollbar's thumb by touch; click its arrow by touchpad on the last pixel column | Both scroll. | |
| C8 | Park the mouse on the right edge, then swipe in twice by touch | The second swipe opens the bar. | |
| C9 | Rotate the screen; change the scale in Settings > Display; plug in a monitor if one is at hand | A new `edges: strip on` line each time; the bar opens at the right size on the monitor where it was invoked. | |
| C10 | Settings > Bluetooth & devices > Touch: turn the edge swipes on while the mode is on, swipe, then turn them off again | On: `edges: ... no strips`, Windows' own panel opens. Off: our bar again. | |
| C11 | Restart Explorer with the mode on | Swipe, corners, Win+C and Win+I still work. | |
| C12 | Open the bar, then suspend the app process | Only the bar's area freezes; the rest of the screen works; typing works within a second; within 20 s a new app runs, with nothing of ours left on screen. | |
| C13 | Open the bar, sleep the PC with the power button, wake it | Nothing of ours left on screen; swipes work. | |
| C14 | Swipe the charms in while a video plays, and while a window is being dragged | The bar still follows the finger smoothly. | |
| C15 | Over an elevated app with focus: Win+C, then a touch swipe | Win+C goes to Windows (spec's known limit); the swipe opens the bar. | |
| C16 | `scripts/build.ps1 -Arch x64`; run `build\x64-debug\src\app\metro11.exe` (under emulation); Win+C and a swipe | As the ARM64 build. | |
| C17 | Power menu > Sleep | Screen off; Kernel-Power 506 with `Reason: SC_MONITORPOWER`; sign-in on waking. | |
| C18 | Power menu > Restart (last) | Windows restarts, installing pending updates as its own Restart does. | |
| C19 | Power menu > Shut down (optional, last) | Windows shuts down, installing pending updates. | |
````

- [ ] **Step 2: Run the session**

1. Ask the user for about 45 minutes with the 2-in-1.
2. Run `scripts/build.ps1 -Arch arm64`.
3. Run rows C1–C17 with the user, with the commands from Tasks 5–10. Also re-run the app-core rows A2, A3, A4, A6, A7 and A9, because this plan rewired the mode switch and the app's startup.
4. Fill in each Result: `pass` or `fail: <what happened>`, the date, and the commit, as in the plan 2 section.
5. For each failure: fix it in the task that owns the code, re-run that task's device check, and re-run the row.
6. Ask the user whether the bar, the clock box, the pane and their motion look like Windows 8.1. List what looks off in the ledger for Plan 6's reference pass.

- [ ] **Step 3: Commit, then the rows that end the session**

```bash
git add docs/checklists/robustness.md
git commit -m "docs: add the charms rows to the robustness checklist"
```

Rows C18 and C19 restart or shut down the PC and end this Claude Code session. Run them last, only if the user agrees. Write their result at the start of the next session.

---

### Task 12: The right edge's width from the tray menu

The user asked for this on the device, 2026-12-12, after trying the right strip at 6 and 4 DIP [U]. It runs right after Task 8, so before Tasks 9-11.

**Files:**
- Modify: `src/core/settings.h`, `src/core/settings.cpp`, `src/core/settings_test.cpp`, `src/app/edges.h`, `src/app/edges.cpp`, `src/app/app.cpp`, `docs/superpowers/specs/2026-12-05-metro11-design.md`

**Interfaces:**
- Consumes: `kRightStripDip` (Task 3); `RefreshEdges` (Task 7); `LoadedSettings::Parsed()` (Task 2).
- Produces:

```cpp
struct Settings { ...; float rightStripDip = kRightStripDip; };   // JSON "rightStripDip"
void SetRightStripWidth(float dip);                              // edges.h
```

- In `app.cpp`: `ChangeSettings(...)`, shared by `SetMode` and the width menu.

How it works:
- **The menu.** The tray menu gets a "Right edge width" submenu with 2, 4, 6 and 8 DIP (the user cut it from six values on 2026-12-12), and a tick on the current width.
- **A choice** applies at once (the strips are rebuilt) and is saved in `settings.json`.
- **Hand edits.** The file is the base for every change, so values edited by hand are kept, like the exclusions.
- **Bad values.** A width outside 1-16 DIP in the file falls back to the default. A value that isn't a number makes the file broken, like any wrong-typed key.

- [ ] **Step 1: Write the failing tests**

In `src/core/settings_test.cpp`, after the `// exclusions that aren't strings are skipped` check, add:

```cpp
    // the right edge's width: kept when 1-16 DIP; other numbers give the default; not a number: broken
    CHECK(Settings{}.rightStripDip == 4.0f);
    CHECK(SettingsFromJson("{\"rightStripDip\":5}")->rightStripDip == 5.0f);
    CHECK(SettingsFromJson("{\"rightStripDip\":99}")->rightStripDip == 4.0f);
    CHECK(SettingsFromJson("{\"rightStripDip\":0.5}")->rightStripDip == 4.0f);
    CHECK(!SettingsFromJson("{\"rightStripDip\":\"wide\"}").has_value());
    Settings narrow;
    narrow.rightStripDip = 3;
    CHECK(SettingsFromJson(SettingsToJson(narrow)) == narrow);
```

Run the build and test command.
Expected: a compile error in `settings_test.cpp`: `rightStripDip` is not a member of `Settings`.

- [ ] **Step 2: Add the setting**

In `src/core/settings.h`, add `#include "edge_geometry.h"` and replace `struct Settings` and the comment line below it with:

```cpp
struct Settings {
    bool mode = true;                               // Windows 8 mode on
    std::vector<std::wstring> maximizeExclusions;   // exe names forced maximize leaves alone, e.g. L"vlc.exe"
    float rightStripDip = kRightStripDip;           // the right edge strip's width; the tray menu sets it [U]
    bool operator==(const Settings&) const = default;
};

// settings.json: {"version":1,"mode":true,"maximizeExclusions":["vlc.exe"],"rightStripDip":4}
```

In `src/core/settings.cpp`:

1. In `SettingsToJson`, before `return`, add:

```cpp
    o.SetNamedValue(L"rightStripDip", JsonValue::CreateNumberValue(s.rightStripDip));
```

2. In `SettingsFromJson`, before `return s;`, add:

```cpp
    if (o.HasKey(L"rightStripDip")) {
        const IJsonValue v = o.GetNamedValue(L"rightStripDip");
        if (v.ValueType() != JsonValueType::Number) return std::nullopt;
        const double dip = v.GetNumber();
        if (dip >= 1 && dip <= 16) s.rightStripDip = float(dip);   // other numbers: the default
    }
```

Run the build and test command.
Expected: `100% tests passed, 0 tests failed out of 10`.

- [ ] **Step 3: The strips take the width**

In `src/app/edges.h`, below `RefreshEdges`, add:

```cpp
void SetRightStripWidth(float dip);   // the tray menu's choice; rebuilds the strips if they're up
```

In `src/app/edges.cpp`:

1. Below `HWND g_app = nullptr;` add `float g_rightDip = kRightStripDip;   // the right strip's width (settings.json)`.
2. In `RefreshEdges`, change `kRightStripDip` to `g_rightDip`.
3. At the end of the file, add:

```cpp
void SetRightStripWidth(float dip) {
    g_rightDip = dip;
    RefreshEdges();   // does nothing while the mode is off
}
```

- [ ] **Step 4: The tray menu and one way to change settings**

In `src/app/app.cpp`:

1. Add `#include <functional>`.
2. Replace `constexpr UINT kCmdToggleMode = 1, kCmdQuit = 2;` with:

```cpp
constexpr UINT kCmdToggleMode = 1, kCmdQuit = 2, kCmdWidth = 100;   // kCmdWidth + DIP: the right edge's width
constexpr int kWidths[] = {2, 4, 6, 8};                       // the tray menu's right-edge widths, DIP
```

3. Above `void ShowMenu(`, add:

```cpp
// Changes settings the UI owns, then saves the file. The file may hold hand edits since start (v1 has no UI for the
// exclusions), so a file that was read and parsed is the base. A broken one is set aside as .bad and the settings in
// memory are saved; a missing one is recreated from memory; one that can't be read is left alone and not saved over.
// The right edge's width applies at once, hand edits included.
void ChangeSettings(const std::function<void(Settings&)>& change) {
    const LoadedSettings disk = LoadSettings(SettingsPath());
    if (disk.Parsed()) g_settings = disk.settings;
    change(g_settings);
    if (disk.unreadable) Log("app: settings.json can't be read, so the change isn't saved");
    else SaveSettings(SettingsPath(), g_settings);
    SetRightStripWidth(g_settings.rightStripDip);
}
```

4. In `ShowMenu`, replace the line `AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);` with:

```cpp
    const HMENU widths = CreatePopupMenu();   // destroyed with the menu
    for (const int dip : kWidths) {
        const std::wstring label = std::to_wstring(dip) + L" DIP" + (float(dip) == kRightStripDip ? L" (default)" : L"");
        AppendMenuW(widths, MF_STRING | (float(dip) == g_settings.rightStripDip ? MF_CHECKED : 0u), kCmdWidth + dip,
                    label.c_str());
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(widths), L"Right edge width");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
```

5. In `ShowMenu`, replace `else if (cmd == kCmdQuit) QuitNow();` with:

```cpp
    else if (cmd == kCmdQuit) QuitNow();
    else if (cmd > kCmdWidth && cmd <= kCmdWidth + 16) {
        const float dip = float(cmd - kCmdWidth);
        ChangeSettings([dip](Settings& s) { s.rightStripDip = dip; });
        Log("app: right edge width %g DIP", double(dip));
    }
```

6. Replace the body of `SetMode` with:

```cpp
    ChangeSettings([on](Settings& s) { s.mode = on; });
    on ? EnterModeNow() : ExitModeNow();
    UpdateTip();
```

7. In `RunApp`, right after `g_settings = loaded.settings;`, add `SetRightStripWidth(g_settings.rightStripDip);`.

- [ ] **Step 5: The spec**

In `docs/superpowers/specs/2026-12-05-metro11-design.md`, keeping the file's CRLF line endings:
- In section 9.3, change `right 4 DIP (narrowed from 6 on the device, 2026-12-12)` to `right 4 DIP by default (narrowed from 6 on the device, 2026-12-12); the tray menu sets the right width, 2-8 DIP [U]`.
- In section 9.1, change `Tray menu [C]: Enter or Exit Windows 8 mode, and Quit.` to `Tray menu [C]: Enter or Exit Windows 8 mode, the right edge's width [U], and Quit.`

- [ ] **Step 6: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it.
3. Ask the user to open the tray menu.
   Expected: a "Right edge width" submenu, with a tick on "4 DIP (default)".
4. Ask the user to pick 2 DIP.
   Expected:
   - The log says `app: right edge width 2 DIP`, then `edges: strip on 1917,0-1920,1200 at 120 dpi` (2.5 px rounds to 3).
   - `settings.json` has `"rightStripDip":2`.
5. Ask the user to swipe in from the right edge a few times, then pick 4 DIP again.
   Expected: swipes still open the bar, and the strip is back at `1915,0-1920,1200`.
6. Ask the user to choose tray > "Quit", then start metro11 again.
   Expected: the tick stays on the width last chosen.
7. Ask the user to choose tray > "Quit".

- [ ] **Step 7: Commit**

```bash
git add src/core/settings.h src/core/settings.cpp src/core/settings_test.cpp src/app/edges.h src/app/edges.cpp src/app/app.cpp docs/superpowers/specs/2026-12-05-metro11-design.md
git commit -m "feat: set the right edge's width from the tray menu"
```

---

### Task 13: The Settings pane stays under Windows' panels

The user asked for this on the device, 2026-12-13 [U]. It runs after Task 10 (both touch the pane), and before Task 11.

**Files:**
- Modify: `src/app/pane.h`, `src/app/pane.cpp`, `src/app/actions.cpp`, `docs/superpowers/specs/2026-12-05-metro11-design.md`

**Interfaces:**
- Consumes: the pane (Tasks 9-10); `Do` (Task 9).
- Produces: `void KeepPaneForWindowsPanel();` in `pane.h`.

Today the Wi-Fi, Volume, Screen and Keyboard buttons close the pane when they open Windows' panel. After this task the pane stays on screen underneath it. Notifications still closes the pane: Notification Center would cover it almost entirely [U].
- Windows draws its panels above ours: Quick Settings and the Wi-Fi list cover the pane's lower half. The user accepted that.
- When Windows' panel closes and the foreground comes back to the pane (Esc in that panel), the pane carries on as before.
- When the user moves on to anything else (an app, the desktop, the taskbar), the pane closes too.

How it works:
- Before opening a Windows panel, `Do` calls `KeepPaneForWindowsPanel()`.
- For the next 3 s, losing the foreground doesn't close the pane.
- A foreground WinEvent hook, installed while the pane is open, takes the first foreign foreground window in that time as Windows' panel.
- After that, the foreground moving to any other foreign window closes the pane. The foreground coming back to one of ours ends the exception.

- [ ] **Step 1: Keep the pane for Windows' panels**

In `src/app/pane.h`, add at the end:

```cpp
// Before one of Windows' own panels opens from the pane (Wi-Fi list, Quick Settings, the input switcher): the pane stays
// on screen underneath it, and closes once the user moves on to anything else [U].
void KeepPaneForWindowsPanel();
```

In `src/app/pane.cpp`:

1. Below `D2D1_RECT_F g_powerRect{};   // the Power button, in pane DIPs`, add:

```cpp
HWINEVENTHOOK g_foreground = nullptr;   // installed while the pane is open
HWND g_windowsPanel = nullptr;          // Windows' panel, opened from the pane, once it took the foreground
uint64_t g_awaitPanelUntil = 0;         // a Windows panel was asked for: the next foreign foreground window is it

bool KeptForWindowsPanel() { return g_windowsPanel || GetTickCount64() < g_awaitPanelUntil; }

void CALLBACK OnForeground(HWINEVENTHOOK, DWORD, HWND w, LONG, LONG, DWORD, DWORD) {
    if (!g_open || !w) return;
    if (ui::IsOurs(w)) {   // back on the pane (Windows' panel closed with Esc): a tap outside closes it again
        g_windowsPanel = nullptr;
        g_awaitPanelUntil = 0;
        return;
    }
    if (!g_windowsPanel && GetTickCount64() < g_awaitPanelUntil) {   // the panel we asked for
        g_windowsPanel = w;
        g_awaitPanelUntil = 0;
        return;
    }
    if (g_windowsPanel && w != g_windowsPanel) CloseCharms(true);   // moved on: an app, the desktop, the taskbar
}
```

2. In `PaneMessage`, change the `WM_ACTIVATE` line to:

```cpp
        if (LOWORD(wp) == WA_INACTIVE && !ui::IsOurs(reinterpret_cast<HWND>(lp)) && !KeptForWindowsPanel()) CloseCharms(true);
```

3. In `OpenPane`, right after the `if (!g_layer) { ... }` block, add:

```cpp
    if (!g_foreground)
        g_foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnForeground, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
```

4. In `ClosePane`, right after `g_open = false;`, add:

```cpp
    if (g_foreground) UnhookWinEvent(g_foreground);
    g_foreground = nullptr;
    g_windowsPanel = nullptr;
    g_awaitPanelUntil = 0;
```

5. At the end of the file, add:

```cpp
void KeepPaneForWindowsPanel() {
    g_windowsPanel = nullptr;
    g_awaitPanelUntil = GetTickCount64() + 3000;
}
```

In `src/app/actions.cpp`, in `Do`, replace the `WiFi` and `Volume`/`Screen` cases with:

```cpp
    case Action::WiFi:   // Windows' network list [U/P]; the pane stays underneath [U]
        KeepPaneForWindowsPanel();
        OpenUri(L"ms-availablenetworks:");
        break;
    case Action::Volume:   // Quick Settings [P]
    case Action::Screen:
        KeepPaneForWindowsPanel();
        SendKeys({VK_LWIN, 'A'});
        break;
```

and

```cpp
    case Action::Keyboard:   // Windows' own switcher; it moves to the next keyboard at once [U]
        KeepPaneForWindowsPanel();
        SendKeys({VK_LWIN, VK_SPACE});
        break;
```

`Notifications` stays as it is: Notification Center would cover the pane almost entirely, so the pane closes [U]. `PcSettings` (the Settings app) still closes the charms.

- [ ] **Step 2: The spec**

In `docs/superpowers/specs/2026-12-05-metro11-design.md`, section 9.4, keeping the file's CRLF line endings, add to the end of the line `  - Six quick buttons, each with its current value under the icon:` the text ` The pane stays on screen under the Windows panels they open (except Notification Center, which would cover it), and closes once the user moves on to anything else [U, 2026-12-13].`

- [ ] **Step 3: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it.
3. Ask the user to try these, reopening the pane with Win+I when it's gone:
   - Volume: Quick Settings opens over the pane's lower half, and the pane stays. Esc closes Quick Settings, and the pane is still there. A click in Notepad then closes the pane.
   - Notifications: Notification Center opens, and the pane closes.
   - Wi-Fi: the Wi-Fi list opens, and the pane stays. A tap on the pane closes the list, and the pane works as before.
   - Keyboard (one keyboard installed): nothing visible happens, and the pane stays.
   - Change PC settings: the Settings app opens, and the pane closes.
4. Ask the user to choose tray > "Quit".

- [ ] **Step 4: Commit**

```bash
git add src/app/pane.h src/app/pane.cpp src/app/actions.cpp docs/superpowers/specs/2026-12-05-metro11-design.md
git commit -m "feat: keep the Settings pane under the Windows panels it opens"
```

---

### Task 14: The charms' size from the tray menu

The user asked for this on the device, 2026-12-13, after seeing the charms at 150% scale [U]. It runs before Task 11's remaining rows, so those are checked on the final build.

**Files:**
- Modify: `src/core/settings.h`, `src/core/settings.cpp`, `src/core/settings_test.cpp`, `src/app/ui.h`, `src/app/ui.cpp`, `src/app/charms.cpp`, `src/app/corners.cpp`, `src/app/app.cpp`, `docs/superpowers/specs/2026-12-05-metro11-design.md`

**Interfaces:**
- Consumes: `ChangeSettings` (Task 12); `ui::MonitorOf` (Task 6); the corners (Task 8).
- Produces:

```cpp
struct Settings { ...; float charmsScale = 1.0f; };   // JSON "charmsScale"
void ui::SetUiScale(float scale);
float ui::UiScale();
```

What it does:
- A "Charms size" tray submenu with 100%, 120% and 140% scales our charms bar, clock box, Settings pane and Power menu together.
  - 120% at Windows' 125% looks like Windows' 150%.
  - The default is 100%.
  - A choice applies at the next opening (anything open closes) and is saved.
- How: `ui::MonitorOf` multiplies the monitor's scale by the charms size, so all our DIP-based layout grows uniformly.
- Unchanged: the edge strips, the swipe thresholds and the corner zones stay in Windows' DIPs. Two conversions keep touch and mouse lined up with the bigger bar:
  - The finger's x is divided by the charms size.
  - The corners' "bar column" is the bar's width times the charms size.

- [ ] **Step 1: Write the failing tests**

In `src/core/settings_test.cpp`, after the right-edge width checks, add:

```cpp
    // the charms' size: kept when 1-2; other numbers give 1; not a number: broken
    CHECK(Settings{}.charmsScale == 1.0f);
    CHECK(SettingsFromJson("{\"charmsScale\":1.2}")->charmsScale == 1.2f);
    CHECK(SettingsFromJson("{\"charmsScale\":3}")->charmsScale == 1.0f);
    CHECK(!SettingsFromJson("{\"charmsScale\":\"big\"}").has_value());
    Settings big;
    big.charmsScale = 1.4f;
    CHECK(SettingsFromJson(SettingsToJson(big)) == big);
```

Run the build and test command.
Expected: a compile error in `settings_test.cpp`: `charmsScale` is not a member of `Settings`.

- [ ] **Step 2: Add the setting**

In `src/core/settings.h`, add to `struct Settings` after `rightStripDip`:

```cpp
    float charmsScale = 1.0f;                       // our charms, pane and menus drawn larger than Windows' scale [U]
```

and change the settings.json comment line to `// settings.json: {"version":1,"mode":true,"maximizeExclusions":["vlc.exe"],"rightStripDip":4,"charmsScale":1}`.

In `src/core/settings.cpp`:

1. In `SettingsToJson`, before `return`, add:

```cpp
    o.SetNamedValue(L"charmsScale", JsonValue::CreateNumberValue(s.charmsScale));
```

2. In `SettingsFromJson`, before `return s;`, add:

```cpp
    if (o.HasKey(L"charmsScale")) {
        const IJsonValue v = o.GetNamedValue(L"charmsScale");
        if (v.ValueType() != JsonValueType::Number) return std::nullopt;
        const double scale = v.GetNumber();
        if (scale >= 1 && scale <= 2) s.charmsScale = float(scale);   // other numbers: the default
    }
```

Run the build and test command.
Expected: `100% tests passed, 0 tests failed out of 10`.

- [ ] **Step 3: Our UI scales**

In `src/app/ui.h`, below `float Snap(float dip, float scale);`, add:

```cpp
// The charms size from the tray menu (1 = Windows' scale). MonitorOf's scale includes it, so our DIPs are Windows'
// DIPs divided by it: everything we draw grows together. Edge strips and corner zones stay in Windows' DIPs.
void SetUiScale(float scale);
float UiScale();
```

In `src/app/ui.cpp`:

1. Below `HWND g_previous = nullptr;` add `float g_uiScale = 1;   // the charms size (tray menu)`.
2. In `MonitorOf`, change `const float scale = float(dpiX) / 96.0f;` to `const float scale = float(dpiX) / 96.0f * g_uiScale;`.
3. After `Snap`'s definition, add:

```cpp
void SetUiScale(float scale) { g_uiScale = scale; }
float UiScale() { return g_uiScale; }
```

In `src/app/charms.cpp`, in `CharmsSwipeTrack`, convert the finger from Windows' DIPs to ours:

```cpp
void CharmsSwipeTrack(float fingerX) {   // the bar's left edge stays under the finger, up to fully in
    if (g_state == State::Tracking) ui::JumpX(g_panel, std::clamp(fingerX / ui::UiScale(), RestX(), OutX()));
}
```

In `src/app/corners.cpp`, add `#include "ui.h"`, and make the bar column follow the charms size. Replace the line `HotCorner g_corner{CornerParams{8, 24, 8, look::kBarWidth}};` with:

```cpp
HotCorner g_corner{CornerParams{8, 24, 8, look::kBarWidth}};
float g_cornerScale = 1;   // the charms size g_corner was made for: its bar column is the bar's width in Windows' DIPs
```

and, as the first lines of `PollCorners` after the `TouchedLately` check, add:

```cpp
    if (ui::UiScale() != g_cornerScale) {   // the charms size changed: the bar column is wider or narrower now
        g_cornerScale = ui::UiScale();
        g_corner = HotCorner{CornerParams{8, 24, 8, look::kBarWidth * g_cornerScale}};
    }
```

- [ ] **Step 4: The tray menu**

In `src/app/app.cpp`:

1. Below the `kWidths` line, add:

```cpp
constexpr UINT kCmdSize = 1000;                                     // kCmdSize + percent: the charms' size
constexpr int kSizes[] = {100, 120, 140};                           // the tray menu's charms sizes, %
```

2. In `ChangeSettings`, after `SetRightStripWidth(g_settings.rightStripDip);`, add `ui::SetUiScale(g_settings.charmsScale);`.
3. In `ShowMenu`, right after the `AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(widths), L"Right edge width");` line, add:

```cpp
    const HMENU sizes = CreatePopupMenu();   // destroyed with the menu
    for (const int pct : kSizes) {
        const std::wstring label = std::to_wstring(pct) + L"%" + (pct == 100 ? L" (Windows' scale)" : L"");
        AppendMenuW(sizes, MF_STRING | (std::lround(g_settings.charmsScale * 100) == pct ? MF_CHECKED : 0u),
                    kCmdSize + pct, label.c_str());
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(sizes), L"Charms size");
```

4. In `ShowMenu`'s command handling, after the width branch, add:

```cpp
    else if (cmd > kCmdSize && cmd <= kCmdSize + 200) {
        const float scale = float(cmd - kCmdSize) / 100;
        CloseCharms(false);   // the next opening draws at the new size
        ChangeSettings([scale](Settings& s) { s.charmsScale = scale; });
        Log("app: charms size %d%%", int(cmd - kCmdSize));
    }
```

5. In `RunApp`, right after `SetRightStripWidth(g_settings.rightStripDip);`, add `ui::SetUiScale(g_settings.charmsScale);`.
6. Add `#include <cmath>` if it isn't included.

- [ ] **Step 5: The spec**

In `docs/superpowers/specs/2026-12-05-metro11-design.md`, section 10, keeping the file's CRLF line endings, add to the end of the "**Look** [U: Windows 8.1, faithful]: ..." paragraph: ` The charms, clock box, Settings pane and menus can be drawn larger than Windows' scale, 100%, 120% or 140%, from the tray menu [U, 2026-12-13].`

- [ ] **Step 6: Build, then check on the device**

1. Run the build and test command.
   Expected: `100% tests passed, 0 tests failed out of 10`, no `warning C`.
2. Tell the user that metro11 is about to turn Windows 8 mode on, then start it.
3. Ask the user to pick tray > "Charms size" > 120%.
   Expected: the log says `app: charms size 120%`, and `settings.json` has `"charmsScale":1.2`.
4. Ask the user to open the charms with Win+C, a right-edge swipe and a right corner, and the pane with Win+I.
   Expected:
   - All are 1.2 times bigger.
   - The swipe keeps the bar's edge under the finger.
   - The corner hint and the mouse-opened bar close only when the mouse leaves the wider bar.
   - The clock box and pane fit on the screen.
5. Ask the user to pick 100% and open the charms again.
   Expected: the old size. Then 120% again, the user's choice.
6. Ask the user to choose tray > "Quit".

- [ ] **Step 7: Commit**

```bash
git add src/core/settings.h src/core/settings.cpp src/core/settings_test.cpp src/app/ui.h src/app/ui.cpp src/app/charms.cpp src/app/corners.cpp src/app/app.cpp docs/superpowers/specs/2026-12-05-metro11-design.md
git commit -m "feat: set the charms' size from the tray menu"
```

---

## After this plan

- **Plan 4, Start** (as listed in Plan 1):
  - The app list, tiles and layout file. The Start screen, All Apps, customizing and zoom-out.
  - The Windhawk mod, and sign-in landing on Start.
  - Also **Personalize** [U]. The Start charm and Win then open our Start.
  - Also faster hang detection: a full-screen Start can freeze, and the watchdog's 10–20 s is too slow there (Plan 2 note).
- **Plan 5, the switcher and top-edge snap:**
  - The left strip (8 DIP [U]) and the left corners.
  - Win+Tab.
  - The top edge on Raw Input. Its contact parsing is in git: `git show ed124f4:prototypes/edge-spike/main.cpp`, `OnRawInput`.
- **Plan 6, ship:** as listed in Plan 1, plus the motion and look pass against Windows 8.1 references (`motion.h`, `look.h`).
