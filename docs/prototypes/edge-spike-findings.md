# Edge prototype findings (plan 1, task 6)

Device session on 2026-12-05, on the user's 2-in-1.

The prototype's code was deleted in Plan 3; its swipe recognizer and strip geometry moved to `src/core/`. The Raw Input contact parsing for the top edge is still in git: `git show ed124f4:prototypes/edge-spike/main.cpp`, function `OnRawInput`.

## Windows version

Windows 11 26H2, build 26300.9974, ARM64 (Snapdragon). Primary screen 1920 x 1200 at 120 dpi (125%).

## Baseline

- Right-edge swipe opens Notification Center (the notification and calendar panel).
- Left-edge swipe does nothing: the user has Widgets turned off.

## Windows' swipe switches

- Writing `Left_Edgy_Enabled` / `Right_Edgy_Enabled` = 0 under `HKCU\Software\Microsoft\Wisp\Touch` does **not** apply live. Minutes after the write, the right swipe still opened Notification Center, and Settings > Bluetooth & devices > Touch still showed both switches On.
- The Settings switches apply live. Process Monitor shows how: the live touch settings are held in win32k, and the registry is only its saved copy.
  - `SettingsHandlers_Touch.dll` calls `SystemParametersInfoW(0x92, 68, &buf, 0)` to read them, changes the buffer, then calls `SystemParametersInfoW(0x93, 68, &buf, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE)`. Both actions are undocumented; the SDK's `WinUser.h` jumps from 0x91 to 0x9C.
  - The buffer is 17 DWORDs: the 16 `Wisp\Touch` values plus `Wisp\MultiTouch\MultiTouchEnabled`. On every flip, win32k rewrites all 17 registry values from inside the call (the stack runs through `win32u` into the kernel).
  - Left edge = index 14, right edge = index 15, proven by flipping each index and watching the registry and the live behaviour. The other fields are in a different order from the registry; they were not mapped.
  - Verified on the device with no Settings app involved: the API alone turns Windows' right swipe on and off live, both ways.
- `edgy.cpp` now uses these calls. As a guard against another layout on other builds, it re-reads the edge values win32k writes to the registry, and on a mismatch it puts the original buffer back and fails.
- Unexplained: one right swipe, 16 s after a registry-only write, reached our strip.
- Related values found, not edge swipes on the touchscreen: `HKCU\...\PrecisionTouchPad\EnableEdgy` (touchpad, out of scope) and `HKCU\...\Touch\EnableC2DEdgyGesture` (Click to Do, already 0).

## Top edge

- Windows takes quick swipes that start at the top bezel. They never reach our strip, although our strip is the topmost window there (checked with `WindowFromPoint`). Nothing visible happens.
- Touches that start inside the strip, 7-21 DIP from the edge, do arrive, but 5-90 ms late (mean latency of their updates), against under 2 ms on the left and right edges. Windows holds top-edge touches before it lets them go.
- The user: the top only works after holding about 1 s, then dragging.
- No setting found to switch this off. (`AllowEdgeSwipe` is ruled out by the spec.)
- **Raw Input still sees them.** A passive sink (`RIDEV_INPUTSINK`, digitizer page 0x0D, touch screen usage 0x04) logged all 11 quick top swipes (110-220 ms, starting at y = 0.002-0.020 of the screen height). None of them reached the strip. Raw positions, normalized 0-1, match the screen in landscape (x = 1 is the right edge, y = 0 is the top). So the top edge can be built on Raw Input, and because Windows swallows these touches, the app underneath doesn't react to them either.

## Strip width W

**W = 8 DIP** (10 px at 125%), at the plan's limit of 8 but not over it.

Protocol run: `--width 24 --show-strips`, 10 slow and 10 fast swipes per edge, each starting on the bezel.

| Edge | Swipes caught | `downDip` min | median | 95th pct | max |
| --- | --- | --- | --- | --- | --- |
| Left | 20 of 20, all commit | 0.0 | 0.0 | 6.4 | 6.4 |
| Right | 21 of 21, all commit | 0.8 | 0.8 | 7.2 | 7.2 |
| Top (Raw Input start position) | 0 of 21 by the strip | 0.0 | 5.8 | 11.5 | 11.5 |

- W combines left and right. The top doesn't count: its strip catches nothing.
- Per edge it would be left 7 and right 8.
- Earlier informal runs saw left touch-downs up to 17.6 DIP, but those included swipes deliberately started on the strip.

## Thresholds

- Used: the defaults (`engageDip` 12, `commitDip` 120, `flickDipPerMs` 0.5, `backDip` 24, `tapMaxMs` 300).
- They classified every deliberate swipe as `commit` and every in-and-back-out as `back`.
- One quirk: with a strip wider than 12 DIP, a tap that starts 12 DIP or more in counts as engaged, so it is logged as `back`, not `tap`. At W = 8 this can't happen.
- The user's verdict on how they feel: see the decision below.

## Checks C1-C12

Run with `--width 8`, invisible strips, unless noted.

| # | Result | Notes |
| --- | --- | --- |
| C1 | Pass (left, right); fail (top) | Left and right: our placeholder every time, no Windows panels. Top: see "Top edge". |
| C2 | Pass | Maximized Edge: no back navigation, no tab movement, no scrolling from left, top or right swipes. |
| C3 | Pass | User: smooth, no visible lag, on slow and fast swipes. |
| C4 | Pass, with a caveat | System Information: dragging the scrollbar thumb by touch in the middle of its width (about 12 DIP in) works. Touches within 8 DIP of the edge, the outer half of the classic scrollbar, land on our strip: logged as `cancel`, no scrolling. |
| C5 | Pass | Touchpad: Edge tab on the top pixel row, Notepad scrollbar on the rightmost pixel column, Notepad close button in the corner pixel. No `click-on-strip`. |
| C6 | Not run | No pen. |
| C7 | Fail as built; mostly fixed | As built: with the pointer parked on the right edge, the strip stayed click-through and touch swipes went to the app. Fix (committed): any raw touch contact makes the strips catch touch again. Retest: the first touch after parking still goes to the app; every swipe after it works. |
| C8 | Pass | Over maximized admin Terminal: placeholders on left and right, Terminal got no input. |
| C9 | Pass | Over Edge full screen (F11), a full-screen video and the Settings app: placeholder every time, no Windows edge tab. |
| C10 | Pass | Portrait and back: a new `strips` line each time (1200 x 1920, then 1920 x 1200), and swipes work on the new edges. |
| C11 | Pass | Ctrl+C: log ends `edgy,restored`, `exit`; Windows' right swipe works again without signing out. Also passes when quit with `taskkill` (window close). |
| C12 | Pass | `taskkill /f` leaves Windows' swipes off (live state 0/0); `--restore` brings them back live. |

## Latency

- `meanLatencyMs` (QPC now minus `POINTER_INFO::PerformanceCount`) was 0.35-2.5 ms on the left and right edges. `PerformanceCount` seems to be the time the message arrived, not a hardware time, so this is not touch-to-screen latency.
- On the top edge it was 4-91 ms, because Windows holds those touches first.
- The user's rating on the left and right edges: smooth, no visible lag.

## Problems and proposed fixes

1. **The registry switch isn't live.** Fixed in the prototype with `SystemParametersInfo` 0x92/0x93 and the layout guard. They are undocumented, so Plan 2 should:
   - Keep the guard.
   - Check after each Windows feature update.
   - If the guard fails, leave Windows' swipes alone and tell the user to turn them off in Settings.
2. **Windows swallows quick top-edge swipes.** Take the top-edge gesture from Raw Input instead of a strip. Raw digitizer coordinates must be mapped to the screen, for rotation and for which display is the touch display; `GetPointerDeviceRects` gives that mapping.
3. **Parked pointer (C7).** The raw-input return leaves one lost touch, which can reach the app underneath. Without `uiAccess` there is no way to catch that first touch. Accept it.
4. **Scrollbars (C4).** An 8 DIP strip owns the outer half of a classic right-edge scrollbar for touch. Mouse, touchpad and pen are unaffected (C5). Options:
   - Accept it.
   - Use a thinner right strip. In the width run, 6 DIP would have caught 19 of 21 right swipes (8 DIP caught all 21).
5. **`click-on-strip` can be a touch, not a click.** In C7, the app underneath turned the lost touch into a mouse click, and that click hit our strip. Nothing reached the app, so this is harmless, but the log line doesn't prove a real click.
6. **Display changes are handled three times**, once per strip window, because each gets `WM_DISPLAYCHANGE`. Harmless here; the real app should handle display changes in one place.
7. **The overlay could cover the strips.** The full-screen placeholder window would have sat above the strips until its animation ended. Fixed by raising the strips after `Begin`. The real charms and switcher windows must keep the strips on top in the same way.

## Recommendation for plans 2 and 3

Go, with two changes to the design:
- Switch Windows' edge swipes with `SystemParametersInfo` 0x92/0x93 (with the guard), not by writing the registry.
- Take the top-edge gesture from Raw Input.

Left and right edges work as designed:
- 8 DIP strips, pointer messages, default thresholds.
- Mouse pass-through, with the touch-triggered return.
- Restore on every exit path, including a hard kill followed by `--restore`.

Plan 3 builds the real edge input from these parts. Plan 5 (top-edge snap) uses Raw Input.

## The user's decision

2026-12-05:
- **Go** with Plan 2, using:
  - The `SystemParametersInfo` 0x92/0x93 switch with its guard.
  - Side strips.
  - Raw Input for the top-edge gesture.
- **Strip widths:** left 8 DIP, right 6 DIP. The right strip is thinner so that more of a scrollbar stays draggable by touch; the cost is about 1 in 10 right swipes missed.
- **Thresholds:** they felt right; keep the defaults.
- 2026-12-12 (Plan 3 device check): right strip narrowed to 4 DIP. Neither 6 nor 4 DIP leaves Windows 11 Notepad's thin edge scrollbar draggable by touch (it sits in the outermost pixels); the user kept 4 DIP.
