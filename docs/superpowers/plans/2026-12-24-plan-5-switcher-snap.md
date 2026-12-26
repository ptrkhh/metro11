# metro11 Plan 5: Switcher and snapping

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The left and the top edge work as in Windows 8.1:
- Swipe in from the left: the previous app follows the finger as a live picture. Swipe in and back out: a strip with all open windows.
- The same by mouse, from the top-left corner.
- Drag an app down from the top edge, or out of the strip, to a side: it snaps there.

**Architecture:** One module, `switcher`, owns the strip; one, `card`, the picture that follows a finger; one, `snap`, has Windows snap a window.
- The pictures are DWM thumbnails: Windows' own, live, and documented.
- Which window comes next, where a dropped picture goes and how a list glides are pure functions in `metro11_core` with tests.

**Tech Stack:** as Plan 4c. Nothing new to install. `dcomp.lib` for the frame clock and `hid.lib` for the top edge, both of the Windows SDK.

**Spec:** `docs/superpowers/specs/2026-12-05-metro11-design.md`, sections 9.3, 9.6, 9.7, 10, 11. Findings on the edges: `docs/prototypes/edge-spike-findings.md`.

**How this plan is written:** as Plan 4c. Pure logic comes with its tests and signatures. UI tasks give behaviour, values and interfaces; the design inside those limits is the implementer's.
- **Left out:** closing an app by dragging it down (spec 4); three windows side by side; passing touches on to thin scrollbars at the edges (skipped by the user, 2026-12-24).

## Decisions made before this plan

The user, 2026-12-24:
- **Swipes soon after each other go further back** through the windows, as in Windows 8. After a few seconds in one window, the next swipe brings the one before it again [U].
- **The window in front isn't in the strip** [U].
- **One plan for all of it** [U], with a test version once the switcher works.
- **With two apps snapped side by side,** what brings "the previous window" (the swipe, the top-left corner) skips the one that is in sight already, and brings the last one that isn't [U]. The strip still lists it.
- **A drag from the top edge** takes the app under the finger, also if the one beside it is in use [U].
- **A window that is switched to is always maximized,** also one that was snapped before [U, 2026-12-26].
- **A swipe from the left that pauses** can be dropped at either side: the window snaps there. With two apps side by side it takes that side's place, and the other one stays [U, 2026-12-26].
- **Win+Tab stays Windows' own** (Task View) [U, 2026-12-25]. The strip has no key of its own; Alt+Tab switches as ever.
- **A picture dragged out of the strip** [U]: dropped in the middle, its window opens full screen; at the right side or just beside the strip, it snaps there; back on the strip, or with Esc, nothing changes. The strip stays while dragging, and an outline shows where the window would go. Over the strip there is none.

Looked up, 2026-12-24: in Windows 8.1 a space and a vertical bar appeared at the side where the app would go. No source found says how near to the side that was, or what a drop in the middle did. The user may record it in a virtual machine with Windows 8.1; then those values win. The strip's menu had Insert left, Insert right and Close.

Measured on the user's PC, 2026-12-24 (`.superpowers/keep/thumb-probe`):
- `DwmRegisterThumbnail` works in a window like `ui::Layer`, also for a minimized window. Moving a picture (`DwmUpdateThumbnailProperties`) takes 0.02-0.03 ms.
- A picture covers everything that the compositor draws in the same window. So frames go around a picture, and what must be over one is in a window of its own.
- The compositor can't move a picture. metro11 moves it, once per frame.
- A source window wholly outside the screens gives no picture.

From the logs of the edge prototype and of metro11, 2026-12-24:
- 54 swipes in from the top began 0-19 DIP from the edge: 37 within 8 DIP, 13 at 8-12, 4 further in. (Some were begun further in on purpose; in the measured run none was beyond 12.)
- Of 479 swipes from the right, all 56 classified as "back" had been 56 DIP in or more: none was a short flick.

Calls of this plan's own (each a [C] for the user to check on the device):
- **Snap areas:** a quarter of the free width at each side.
- **A pause** is 300 ms in which the finger stays within 12 DIP. The outline shows then, and from then on the place counts, not the speed.
- **"A few seconds"** is 3. A window that was only passed on the way doesn't count as used; the one where the swipes end does, also if the user then chooses another at once.
- **The strip:** Windows 8's measures (Task 7b), with a size of its own (Task 6b). All are the same size, whatever the window's: its picture fills the width and is cut off at the bottom, as in Windows 8 [U, 2026-12-26]. Start's button at the bottom is the same square, in the same place, as the bottom-left corner's [U, 2026-12-26].
- **The mouse:** the top-left corner shows a picture of the previous window; a click switches, each further click goes further back. 24 DIP down along the edge, the strip opens.
- **The menu** of a picture (hold, or right-click): Snap left, Snap right, Close.
- **Only this desktop:** windows on other virtual desktops aren't in the strip.
- **While an app is dragged down from the top,** Start's background colour is behind it.
- **A strip along the top,** 12 DIP, for touch only: slow drags would else also move the app's title bar. It is as wide as the zone in which a swipe from the top may begin: with 8 DIP, up to one slow swipe in four would reach the app too. The cost: a tap in the topmost 12 DIP does nothing.

With the user's yes to this plan, it is committed together with these changes of the spec (`docs: plan 5, switcher and snapping`): the user's decisions above in 9.6 and 9.7; "Drag a thumbnail out to switch, or drop it at a side of the screen to snap it" becomes the four places above; 9.3 gets the strip along the top; 10 gets that live pictures of windows are moved by metro11 itself, once per frame.

## Global Constraints

- Windows 11 24H2 and newer; ARM64 and x64 builds. Runs as a normal user, never elevated, no `uiAccess`, no network. One instance. Per-monitor DPI aware (v2).
- "Anything that follows a finger is at most one frame behind the latest touch position." "No dropped frames." Nothing on the UI thread takes more than 8 ms while a finger is down.
- The UI thread never waits on another app's window: no `SendMessage` to one, titles by `InternalGetWindowText`, `ShowWindowAsync`, `PostMessage`.
- Failure even if it works: "A full-screen overlay of ours that stays up when our app hangs." The card's window is only there while a finger or button is down, and for the 300 ms after.
- A mouse, touchpad or pen click at an edge always reaches the app.
- Keys are only ever sent to a window that has the foreground in that moment, checked right before.
- Window titles and pictures are never logged or stored. The log may name programs, as today.
- The build prints no `warning C`; every test passes.

## Review Focus

1. **A gesture that ends in any way** leaves nothing on the screen: cancelled by Windows, a second finger, rotation, the window closing under it, the mode ending, Explorer restarting.
2. **The right window.** What the picture shows is what comes forward, snaps or closes, also if the list has changed meanwhile.
3. **Win is never left down** and Windows' Start never opens by itself after a snap.
4. **Forced maximize and snapping agree:** a snapped window stays snapped; a drop in the middle ends maximized.
5. **No regressions:** charms swipe, corners, Start under Search, scrolling and clicking at the edges.

## File Structure

```
src/core/                         metro11_core: pure logic, CTest tests beside it
  recent_windows.h/.cpp (+_test)  which window was used when; what the next swipe brings
  drop_place.h/.cpp (+_test)      where a dropped picture's window goes
  glide.h/.cpp (+_test)           a list that glides on after a flick, frame by frame
  edge_swipe.h, edge_geometry.*   + the top edge
  hot_corner.*                    + the top-left corner
src/app/
  edges.*                         strips at the left, right and top
  raw_touch.h/.cpp                the touchscreen's contacts from Raw Input, for the top edge
  windows.h/.cpp                  the windows a user can switch to (out of launch.cpp); when each was in front
  picture.h/.cpp                  a live picture of a window; a clock that ticks once per frame
  card.h/.cpp                     the picture under a finger, its outline and its landing
  switcher.h/.cpp                 the strip
  snap.h/.cpp                     Windows snaps a window to a side
```

The build and test command, in every task: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`. It must end with `100% tests passed` and print no `warning C`.

---

### Task 1: The rules

**Files:** create `src/core/recent_windows.*`, `drop_place.*`, `glide.*` and their tests; modify `src/core/CMakeLists.txt`.

```cpp
// recent_windows.h: a window is a number here (its HWND), 0 is Start.
class RecentWindows {
public:
    void Front(uintptr_t w, uint64_t nowMs);   // it came to the front, however
    // `open`, the one used last first; those never seen in front follow in the order they have (the Z order).
    std::vector<uintptr_t> Order(const std::vector<uintptr_t>& open, uint64_t nowMs);
    // `open` is always what is open now, so a window that has closed needs no notice.
    // What a swipe brings while `current` is in front; 0: there is nothing. It may be asked again: nothing changes until Went.
    uintptr_t Previous(const std::vector<uintptr_t>& open, uintptr_t current, uint64_t nowMs);
    void Went(uintptr_t w, uint64_t nowMs);    // the swipe was made
};
// drop_place.h
enum class DropPlace { Cancel, Left, Right, Full };
// x: the pointer, from the monitor's left. strip: the width of the strip while it shows, else 0. sides: the window can be snapped.
DropPlace PlaceAt(float x, float width, float strip, bool sides);
// glide.h: where a list is `ms` after it was let go at `from` with `velocity` (per second), within 0 and `end`
float GlideAt(float from, float velocity, float ms, float end);
bool GlideOver(float velocity, float ms);   // slower than 5 DIP per second
```

- [ ] **Step 1:** Write the tests. They fail to compile.

```cpp
// recent_windows_test.cpp
using V = std::vector<uintptr_t>;
RecentWindows r;
const V open{4, 3, 2, 1};
CHECK(r.Order(open, 0) == open);   // none was in front yet
r.Front(1, 0);
r.Front(2, 10'000);
CHECK((r.Order(open, 10'000) == V{2, 1, 4, 3}));
CHECK(r.Previous(open, 2, 20'000) == 1);
CHECK(r.Previous(open, 2, 20'100) == 1);   // that swipe was cancelled
r.Went(1, 20'200);
r.Front(1, 20'250);
CHECK(r.Previous(open, 1, 21'000) == 4);   // soon after: further back
r.Went(4, 21'100);
r.Front(4, 21'150);
CHECK(r.Previous(open, 4, 22'000) == 3);
CHECK(r.Previous(open, 4, 24'200) == 2);   // it stayed on 4: back to where it began, not to 1, which was only passed
CHECK((r.Order(open, 24'200) == V{4, 2, 1, 3}));
r.Went(2, 24'300);
r.Front(2, 24'350);
r.Front(3, 24'400);                        // the user chose another one some other way: that ends the walk
CHECK(r.Previous(open, 3, 24'500) == 2);   // where the swipes ended counts as used, however short
CHECK((r.Order(open, 24'500) == V{3, 2, 4, 1}));
CHECK(r.Previous(open, 0, 40'000) == 3);   // from Start: the last one
CHECK(r.Previous({5}, 5, 50'000) == 0);    // no other
CHECK(r.Previous({}, 0, 50'000) == 0);
CHECK(r.Previous({4, 2, 1}, 0, 60'000) == 2);   // 3 has closed
{   // all of them, one after the other, then round again
    RecentWindows q;
    const V three{1, 2, 3};
    uint64_t t = 0;
    uintptr_t at = 1;
    q.Front(1, t);
    for (const uintptr_t next : {2, 3, 1, 2}) {
        CHECK(q.Previous(three, at, t += 500) == next);
        q.Went(next, t);
        q.Front(next, t);
        at = next;
    }
}
// drop_place_test.cpp: the strip takes 216 of 1536, so a quarter of what is free is 330
CHECK(PlaceAt(100, 1536, 216, true) == DropPlace::Cancel);
CHECK(PlaceAt(217, 1536, 216, true) == DropPlace::Left);
CHECK(PlaceAt(545, 1536, 216, true) == DropPlace::Left);
CHECK(PlaceAt(547, 1536, 216, true) == DropPlace::Full);
CHECK(PlaceAt(1205, 1536, 216, true) == DropPlace::Full);
CHECK(PlaceAt(1207, 1536, 216, true) == DropPlace::Right);
CHECK(PlaceAt(0, 1536, 0, true) == DropPlace::Left);        // from the top edge there is no strip
CHECK(PlaceAt(1500, 1536, 216, false) == DropPlace::Full);  // it can't be snapped
CHECK(PlaceAt(100, 1536, 216, false) == DropPlace::Cancel);
// glide_test.cpp
CHECK(GlideAt(100, 0, 500, 1000) == 100);
CHECK(GlideAt(100, 1000, 100, 1000) > 150 && GlideAt(100, 1000, 100, 1000) < 200);
CHECK(GlideAt(900, 5000, 2000, 1000) == 1000 && GlideAt(100, -5000, 2000, 1000) == 0);   // it stops at the ends
CHECK(!GlideOver(1000, 100) && GlideOver(1000, 4000));
```

- [ ] **Step 2:** Write the code. All tests pass. Commit: `feat: which window a swipe brings, and where a dropped one goes`.

### Task 2: Can Windows be asked to snap? (trial, before anything is built on it)

**Files:** none in the repo; a throwaway program in `.superpowers/keep/snap-trial`, which only the user starts.

It has two buttons, "Left" and "Right". After a press it waits until the user has brought a window to the front, and does what `SnapWindow` in Task 7 will do, with a log of each step.

- [ ] **Step 1:** Build it. With two windows snapped side by side, it also logs the `DWMWA_EXTENDED_FRAME_BOUNDS` of both: if the halves overlap by some pixels, "in sight" (Task 4) allows for that.
- [ ] **Step 2:** The user tries it with a desktop app, a Store app, Edge, File Explorer, a window that is snapped already, and one that runs as administrator. Then two of them with the screen in portrait: Windows is said to put snapped windows above each other there. metro11 runs in Windows 8 mode.
- [ ] **Step 3:** Write down what worked. If Win+Left and Win+Right don't do, or give no left and right half in portrait, stop and ask the user before Tasks 7 and 8; the switcher doesn't depend on it.

### Task 3: Strips on both sides

**Files:** `src/app/edges.*`, `src/core/edge_swipe.h`, `edge_geometry.*` and tests.

- A strip has an `Edge`. Left: 8 DIP, only while Windows' own left swipe is off, and only where no other monitor lies beyond that edge. Everything else is as on the right.
- A gesture goes to the charms or to the switcher: `bool SwipeBegin(HMONITOR)`, `SwipeTrack(D2D1_POINT_2F)`, `SwipeEnd(SwipeResult)`. The left strip has its own `commitDip`: 80.
- From Plan 3's list: `WM_POINTERCAPTURECHANGED`, and a `WM_POINTERUP` with `IS_POINTER_CANCELED_WPARAM`, are `Cancel`, never a commit; a display change rebuilds the strips once; `RegisterClassW`, `CreateWindowExW`, `GetMonitorInfoW` and `SetWinEventHook` that fail are logged.

- [ ] **Step 1:** Tests: `StripRect` and `InwardDip` for the left edge on a monitor that doesn't begin at 0. (What Windows cancels is decided in `edges.cpp`; the checklist has it.)
- [ ] **Step 2:** Build it. The right edge behaves as before (checklist C1-C3, C5). Commit: `feat: a strip at the left edge`.

### Task 4: The previous window under the finger

**Files:** create `src/app/windows.*`, `picture.*`, `card.*`; modify `launch.cpp`, `edges.cpp`, `start.*`, `turn.*`, `app.cpp`, `src/app/CMakeLists.txt` (`dcomp.lib`).

```cpp
// windows.h
std::vector<HWND> SwitchableWindows();   // as Alt+Tab: on this desktop, minimized ones too, in Z order. Not ours
HWND SwitchableOf(HWND w);               // the one that w belongs to, w itself or the window of a dialog (GA_ROOTOWNER); null: none
std::vector<HWND> OutOfSight();          // SwitchableWindows without those in sight beside the one in front: for Previous
RecentWindows& Recent();                 // fed by the foreground hook, with SwitchableOf; what belongs to none is ignored
bool GoTo(HWND w);                       // how every tap, key and gesture brings a window forward. False: Windows refused
// picture.h: UI thread only
class LivePicture {                      // of `source`, in `layer`; gone with the object
public:
    LivePicture(HWND layer, HWND source);
    void Place(const RECT& px, BYTE opacity = 255);   // in the layer's client pixels
    SIZE Source() const;
};
void EveryFrame(std::function<bool(double ms)> step);   // once per frame of the display, until it returns false
```

- `SwitchableWindows` is `Candidate` of `launch.cpp` and Alt+Tab's rule: with `WS_EX_APPWINDOW` an owned or tool window counts too. A window without a title doesn't. `Candidate` itself doesn't change: an app that is starting may have no title yet.
- **The window in front,** here and in all later tasks, is `SwitchableOf` the foreground window. If that is none (the taskbar, Search), it is the first of `SwitchableWindows` that isn't minimized or always on top (`WS_EX_TOPMOST`; those come first in the Z order). With Start open there is none. Else a swipe over an app with an open dialog, or with the taskbar up, would bring that same app.
- **In sight** is a snapped window, not minimized, that no switchable window above it overlaps. Always-on-top windows don't count as overlapping: a small floating video hides no app. Compare `DWMWA_EXTENDED_FRAME_BOUNDS`: `GetWindowRect` has invisible borders, which overlap. With Start open nothing is in sight.
- **`GoTo`** is `SwitchTo`, and:
  - The window's last active popup (`GetLastActivePopup`) gets the foreground, if it is visible: its own window doesn't react while a dialog is open.
  - Right before, Start is told that what comes forward now isn't from Windows Search, as a press on Start tells it (`g_search.on`, `start.cpp`). Else, after a search, Start would flip the app open from where Search was, or come back over it.
- `EveryFrame` waits on a thread of its own (`DCompositionWaitForCompositorClock`) and posts one message per frame; it never queues a second one. With the display off that call returns at once and fails: then the thread sleeps 16 ms, and goes on.
- The compositor doesn't run a picture's motion, so its place on the main curve comes from `MainCurveAt` in `turn.cpp`, which `turn.h` then declares.
- The card is 40% of the monitor's width, with the window's own proportions, its middle at the finger's height, and slides in with its right edge at the finger.
- Let go: `Commit` switches to the window (`GoTo`), and the card grows in 250 ms on the main curve to where the window will be: its half if it is snapped, else the monitor. It goes once the window is in front and fills that place (`FillsScreen`), after 300 ms at the latest. For a window on another monitor it just goes.
- `Back` opens the strip (Task 5; until then it cancels). Else, and if Windows refuses, the card slides back out in 167 ms; then the swipe wasn't made (no `Went`).
- No other window: the swipe does nothing. Over a splash, or while a tile is dragged: nothing. The charms, a pane or a menu close first.
- A window that closes while its card shows: the card slides out.

- [ ] **Step 1:** Build it. All tests pass.
- [ ] **Step 2:** Measure with a log line per swipe: its positions with their times (Task 9 makes tests of them), frames while the finger was down, the longest step, and from letting go to the window being in front. Commit: `feat: swipe in from the left for the previous window`.

### Task 5: The strip

**Files:** create `src/app/switcher.*`; modify `card.*`, `look.h`, `motion.h`, `app.cpp`.

```cpp
void OpenSwitcher(HMONITOR monitor);
void CloseSwitcher(bool animate);
bool SwitcherOpen();
```

- It slides in from the left in 367 ms, takes the keyboard, and lists `Recent().Order(...)` without the window in front. From Start, all windows are in it.
- Tap: switches (`GoTo`), and the picture grows as the card does. Start's cell opens Start, or just closes the strip if Start is open.
- It scrolls by finger with momentum (`GlideAt`), by wheel and by touchpad, also under Start's cell, which stays.
- Esc closes it. No other keys: it can't be opened by keyboard. The picture under the mouse or a finger has a 3 DIP frame in Start's accent around it.
- The menu (`OpenMenu`), for now with Close: `PostMessage(WM_CLOSE)`. The entry goes when the window has gone; an app that asks "Save?" stays. If Windows refuses (administrator): a notice, once per start of the mode.
- A window that opens, closes or changes its title updates the strip in place. Nothing jumps under a finger: while one is down, the change waits.
- A tap or click outside closes it, as does any other window that comes forward.
- `Order` is taken when it opens and doesn't change while it is open.

- [ ] **Step 1:** Build it with a harness that fills the strip with 1, 5 and 30 windows of its own, and check what is where at the Charms sizes 100%, 120% and 140%, in landscape and portrait, and that titles and frames stay with their pictures in a fast scroll.
- [ ] **Step 2:** All tests pass. Commit: `feat: the switcher's strip`.

### Task 6: The mouse

**Files:** `src/core/hot_corner.*` and test, `src/app/corners.cpp`, `app.cpp`, `switcher.*`.

- `CornerParams` gets `bool top = true, bottom = true`. The top-left corner uses `HotCorner` with only `top`, and with the distance from the left edge. The bottom-left one stays Start's.
- Hint: a 184 DIP picture of `Previous` slides in at the corner. A click on it switches, and shows the next one. Open: the strip, which goes when the cursor leaves it by more than 24 DIP.

- [ ] **Step 1:** Tests: a corner with only `top` never answers at the bottom.
- [ ] **Step 2:** Build it. All four builds pass. Commit: `feat: the switcher by mouse`.
- [ ] **Step 3:** Copy to `build/try-next8` and give it to the user with a short list of what to try. Go on with Task 7 meanwhile.

### Task 6b: Switcher size, and the tray's options in the Settings charm

From the user, who tried the strip, 2026-12-26 [U]: a size for the switcher in the tray menu, like the charms' and Start's; and the tray menu's options in Charms > Settings as well.

**Files:** `src/core/settings.*` and test, `src/app/app.cpp`, `app.h`, `actions.*`, `pane.*`, `ui.*`, `switcher.*`.

- The tray menu gets "Switcher size": 100%, 120%, 140% (`switcherScale` in settings.json, 100% by default). The strip, its menu and the corner's picture follow it, no longer the Charms size.
- The Settings pane gets "Options" below "Personalize": a page like Personalize's, with the Charms, Start and Switcher sizes, the right edge's width, Start layout (Export, Import) and "Quit metro11". The same functions do the work for both. A choice applies at once, and the page stays open. The tray menu keeps everything.

- [ ] **Step 1:** Tests: `switcherScale` in settings.json: saved, read, missing, out of range.
- [ ] **Step 2:** Build it. All tests pass. Commit: `feat: the tray's options in the Settings charm, and a size for the switcher`.

### Task 7: Snapping, and dragging out of the strip

**Files:** create `src/app/snap.*`; modify `switcher.*`, `card.*`, `app.cpp`.

```cpp
bool CanSnap(HWND w);   // resizable, with a maximize box, and no dialog open: that one would get the keys
// Has Windows snap it on its monitor. `done` gets whether it is snapped now, after 1.5 s at the latest.
void SnapWindow(HWND w, bool left, std::function<void(bool)> done);
```

- The steps, each with a time limit, on a timer: bring it to the front (`GoTo`); maximize it unless it is (from the other half Win+Left only un-snaps it); wait until the user holds no key of Win, Ctrl, Alt or Shift; check that it has the foreground; send Win down, arrow down, arrow up, Win up in one `SendInput`; look for `IsWindowArranged`.
- It fails: the window stays maximized, and a notice says once per start of the mode that Windows didn't allow it for this app.
- **Dragging:** 12 DIP to the right out of a picture lifts it (up and down scrolls). It follows the pointer at 40% of the monitor's width; its place in the strip stays empty. An outline, 3 DIP in Start's accent on a 20% fill, shows `PlaceAt`; from one place to the next it moves in 167 ms.
- Drop: Left and Right snap; Full is `GoTo`, then maximized if it can be, as forced maximize leaves a snapped window alone (in this order: `SwitchTo` restores a minimized one, which would undo it); Cancel lets it slide back in 250 ms. Esc, a second finger or a cancelled touch are Cancel.
- The menu gets Snap left and Snap right, if `CanSnap`.
- **Always maximized:** the swipe, a tap in the strip and a click on the corner's picture end maximized, also for a window that was snapped (a small dialog-like window that can't be, and those the user excluded from forced maximize, stay as they are). The card grows to the whole monitor then.
- **The swipe that pauses:** once the finger has paused, the outline shows `PlaceAt` (no strip, so its left quarter counts too). Drop: Left and Right snap, Full ends maximized. Within 24 DIP of the edge there is no outline, and letting go opens the strip, as without a pause. Without a pause nothing changes: anywhere is Full.
- **Replacing one of two:** C dropped on A's side of A and B leaves B where it is, in sight, and Windows' Snap Assist has nothing to offer.

- [ ] **Step 1:** Build it. All tests pass. Commit: `feat: snap from the switcher`.

### Task 7b: The strip as Windows 8 had it

From the user, 2026-12-26, asked whether to add smaller sizes: "No, just keep faithful to Windows 8/8.1" [U]. So its measures were taken from screenshots: Windows 8 (October 2012) at 1920x1080, and the Consumer Preview at 1920x1080 and 1280x800, all at 100%.

| | Windows 8 | before this task |
| --- | --- | --- |
| Picture | 94 high, as wide as the screen's proportions make it: 168 on 16:9, 150 on 16:10 | 184 x 115 on 16:10 |
| Gap between pictures, and margin around them | 10 to 11 | 16 |
| Strip | 188 on 16:9, 172 on 16:10 | 216 |
| Name | on a dark band over the picture's bottom, 30 high; white, 13, left, 10 from the edge | below the picture |
| Strip's colour | #111111 | black |

**Files:** `src/app/switcher.*`, `look.h`, `corners.cpp`.

- The strip and the corner's picture take these values, in DIP at the Switcher size, 100% as Windows 8's. The name stays the window's title.
- The band and the name lie over a live picture, so they are in a window of their own above the strip, which lets all input through. They move in the same step as the pictures, and are cut off where Start's row begins.
- In portrait the picture keeps the landscape proportions, as before.

- [ ] **Step 1:** Build it. All tests pass. Compare pictures of the harness with the screenshot. Commit: `feat: the strip has Windows 8's measures`.

### Task 7c: The strip comes with the finger

From the user, 2026-12-26 [U]: "When swiping an app back to the left edge, there should be a hint where the strip half-appears. [...] The closer the finger is to the edge, the more of the strip slides in, the further the finger, the strip slides back out."

**Files:** `src/app/card.*`, `switcher.*`, `src/core/edge_swipe.*` and test.

- It begins once the swipe has been 80 DIP in (`commitDip`) and comes back: none of the strip at its own width from the edge, all of it at 24 DIP, in proportion between, both ways, as often as the finger turns.
- Let go nearer than 80 DIP after that: the strip opens from where it is, and the card slides out. From 80 DIP on: as before, and the strip slides back out. A swipe that never got 80 DIP in shows nothing of it and is cancelled as before.
- After a pause the outline goes where the strip would open, so Left is from 80 DIP to the quarter.
- The strip lies over the card. It has no keyboard until it opens. Cancelled, lost, a second finger: it slides out, or is gone at once where the card is.
- What it costs is spread over frames: nothing over 8 ms while the finger is down.

- [ ] **Step 1:** Tests in core: how much of the strip shows for a list of positions, and what letting go does, with and without a turn.
- [ ] **Step 2:** Build it. All tests pass. Commit: `feat: the strip slides in with the finger`.

### Task 8: The top edge

**Files:** create `src/app/raw_touch.*`; modify `edges.*`, `card.*`, `app.cpp` (`WM_INPUT` hands its input on), `src/core/edge_geometry.*` and test, `src/app/CMakeLists.txt` (`hid.lib`).

```cpp
// raw_touch.h
struct Contact { UINT32 id; float x, y; bool down; };   // 0 to 1 across the touchscreen as it is built in
std::vector<Contact> ReadContacts(HRAWINPUT input);
// edge_geometry.h
POINT OnMonitor(float x, float y, DWORD orientation, const RECT& monitor);   // DMDO_DEFAULT, _90, _180, _270
```

- `ReadContacts` is `OnRawInput` of `git show ed124f4:prototypes/edge-spike/main.cpp`, and reads the contact count (`HID_USAGE_DIGITIZER_CONTACT_COUNT`): what a report holds beyond that many contacts isn't valid, and could end a real one. In hybrid mode the first report of a frame has the count for all of them, the others 0.
- One touchscreen: with two, the top edge works on the first.
- A contact that begins within the strip (12 DIP, one constant for both) is a swipe from the top edge; a second finger ends it. Only one edge has a gesture at a time: none begins here while a side strip has a finger, as in the corners, nor the other way round. `EdgeSwipe` decides when it is one (12 DIP inward), so a drag along the edge never is.
- It takes the topmost of `SwitchableWindows` where the finger came down. Its picture begins where the window is, at full size, and shrinks to 40% of the monitor's width over the first 200 DIP, then follows the finger. In the window's place is Start's background colour; an app beside it stays in sight.
- Let go after less than 120 DIP: back to where it was. Else `PlaceAt` with no strip: Left and Right snap, Full ends maximized, as in Task 7. It never closes or minimizes the window.
- On Start, under a splash, or without a window there: nothing.
- The strip along the top takes touches only, and does nothing with them.

- [ ] **Step 1:** Tests for `OnMonitor`: all four corners in all four orientations.
- [ ] **Step 2:** Build it. All tests pass. Commit: `feat: drag an app down from the top edge to snap it`.

### Task 8b: Top and bottom in portrait

From the user, 2026-12-26 [U]: in portrait "I prefer the snap to be top&bottom instead of left&right". Tried with the user that day (`.superpowers/keep/snap-trial`): Win+Alt+Up on a maximized window gives the top half, every time. Win+Alt+Down on a maximized one only restores it; right after Win+Alt+Up it gives the bottom half: 13 of 17 tries, among them the last 9. In the other four something else took the foreground on the way, probably Windows' Snap Assist. So metro11 brings the app back once and goes on, unless another app came forward.

**Files:** `src/core/drop_place.*` and test, `src/app/snap.*`, `card.*`, `switcher.*`, `docs/checklists/robustness.md`.

```cpp
// drop_place.h
enum class DropPlace { Cancel, Left, Right, Top, Bottom, Full };
// at: the pointer, from the monitor's top left. A monitor that is higher than wide has Top and Bottom, any other Left and Right.
DropPlace PlaceAt(D2D1_POINT_2F at, D2D1_SIZE_F monitor, float strip, bool sides);   // or two floats each, without Direct2D in core
// snap.h
void SnapWindow(HWND w, DropPlace half, std::function<void(bool)> done);
```

- **Where:** the upper and the lower quarter of the monitor's height, wherever across. Over the strip it is Cancel, between the quarters Full.
- **The swipe that pauses:** the finger's height decides. Nearer than 80 DIP to the edge it is the strip, as in landscape.
- **From the top edge:** from 120 DIP on, so Top is from there to the quarter.
- **The outline** marks the upper or the lower half of the work area, on behind the strip. The card travels there after the drop.
- **The menu** has Snap top and Snap bottom.
- **The keys:** Top is Win+Alt+Up. Bottom is Win+Alt+Up, and once the window is snapped, Win+Alt+Down; before each the foreground and the held keys are checked. It is done when the window is snapped and lies in that half. If only the first half of the way works, the window stays at the top and counts as not snapped.
- Landscape doesn't change in any way.

- [ ] **Step 1:** Tests for PlaceAt in portrait: both quarters, the middle, over the strip, `sides` false; the landscape ones stay as they are.
- [ ] **Step 2:** Build it. All tests pass. Commit: `feat: in portrait, windows snap to the top and the bottom`.

### Task 9: Checklist and device session

**Files:** `docs/checklists/robustness.md`, `src/core/edge_swipe_test.cpp`, the spec.

- [ ] **Step 1:** Add the rows from W1 on: each gesture of 9.6 and 9.7 by touch and mouse; 30 windows; a hung app; an app that closes under the finger; an app run as administrator; an app with an open dialog; a minimized window; a protected window (black); two apps snapped side by side, for the swipe, the corner, Win+Tab, a drop in the middle and a drag from the top over each of them; rotation in mid-gesture; Win+L in mid-gesture (Windows cancels the touch); snapping in portrait; a gesture that begins in a corner of the screen; 100%, 120% and 140%; the taskbar, Search, the charms and a splash each open at the time; a swipe over Start after Search was closed with Esc; leaving the mode in mid-gesture; Win+L with the strip open by Win+Tab; Windows' own Start after Win+Tab.
- [ ] **Step 2:** All four builds pass. Copy to a new `build/try-nextN`.
- [ ] **Step 3:** The user goes through the list. The snap areas, the 3 seconds and the strip's size are tuned to what feels right.
- [ ] **Step 4:** Six swipes from the log become tests of `EdgeSwipe` (spec 14; Plan 3 left them to this plan): quick, slow, in and back out, let go half way, along the edge, and one from the top.
- [ ] **Step 5:** Ask the user before pushing.

---

## Self-review notes (writer's check against the spec)

- 9.6: card (Task 4), flick (`EdgeSwipe`'s, Task 3), list (5), scrolling with a fixed Start (5), dragging out (7), hold menu (5, 7), mouse (6; Win+Tab stays Windows' own), windows of all monitors (4: `SwitchableWindows` doesn't ask for one).
- 9.7: Task 8. "Drop it anywhere else: it goes back to maximized": yes, also a window that was snapped.
- 10: "Animations run on the system compositor" holds for the strip, the outline and the frames, not for the pictures themselves (measured above). They move on the UI thread, once per frame.
- 11: gestures that end in any way: Review Focus 1, rows in Task 9.
- 14: swipes recorded on the device: Task 9.
- Not settled before building: whether Windows snaps on request, and to which halves in portrait (Task 2).
