# Touch lost under hidden layers: findings

Device sessions on 2026-12-26, on the user's 2-in-1. Status: cause and trigger found, fixed in the code. Still to be tried by finger: see the last section.

## In short

- **Trigger:** `SetWindowDisplayAffinity(hwnd, WDA_NONE)` on a window that is hidden. The call need not change anything. Within about 1.5 s Windows gives that window all touch meant for what lies below it, though it stays hidden.
- **In metro11:** the flip from Windows Search did this to every window of the UI thread, hidden ones too, each time Search opened without Start under it (`HideFromPicture` in `search_flip.cpp`). Nothing was logged.
- **It is a fault of Windows** (build 26300.10251): a plain Win32 window does the same. So another program can cause it as well.
- **Fix:** metro11 no longer makes that call for a hidden window (`OutOfPictures` and `BackInPictures` in `ui.cpp`).

## Symptom

The touchscreen did nothing in Edge and in WebView2 apps. Mouse and touchpad worked. To the user, touch seemed to act as a hover.

## What was found first

Two hidden, full-screen `metro11-layer` windows still caught touch. `IsWindowVisible` was false for both. Every window below them lost its touch input.

It is not an Edge bug. A plain Win32 window below them got no `WM_POINTER*` touch either, only the mouse messages Windows makes up (`WM_LBUTTONDOWN` / `WM_LBUTTONUP`). Classic apps can work with those; Edge reported no touch or click to the page.

### Why it showed only in Edge and WebView2

Windows marks the mouse messages it makes from touch (`GetMessageExtraInfo`). Chromium, which Edge and WebView2 are built on, drops the marked ones over its content: it assumes it has already handled the real touch, which here never came. See `HWNDMessageHandler::HandleMouseEventInternal` in Chromium's `ui/views/win/hwnd_message_handler.cc` (read on 2026-12-26, main branch; Edge's own source isn't public).

- Title bars and resize borders are exceptions there, so those can still react to touch in Edge.
- Other apps seem fine, as taps arrive as clicks. They should still lose real touch, such as pinching.
- Chrome and Electron apps should fail as Edge does. Not tested.

## Setup

- Windows 11 build 26300.10251, ARM64, 1920 x 1200 at 125%. Edge and WebView2 159.0.4402.78.
- `build\try-search-flip\metro11.exe`, built 17:37 and started 17:53:34.
- The two windows were `6907F0` and `62059E`, both [0,0,1920,1200], extended style `0x200088` (`Layer` with `exStyle` 0).
- They are Start (`start_view.cpp`, `Create`) and the splash (`splash.cpp`, `OpenSplash`), by size and style. A later run confirmed it: both windows were there once Start had opened an app.

## Evidence

The probe was a 240 x 240 popup, placed at a chosen spot in the Z order with `SetWindowPos`. It was tapped with `InjectTouchInput` and counted `WM_POINTERDOWN` / `WM_POINTERUP`.

| Test | Result |
|---|---|
| Edge test page as a normal window | A real finger gave no events (the user); injected taps gave no touch events. The mouse worked. |
| The same page made topmost | Injected taps and swipes worked. |
| Probe moved down through all 49 topmost windows, twice | Touch arrived below each window above `6907F0`. From `6907F0` down there were only mouse messages. |
| `6907F0` raised to the top | The break went with it: touch above it, mouse messages below. |
| `6907F0` moved to x = -9000 while hidden | No change. |
| `6907F0` shown (`SW_SHOWNA`), hidden 60 ms later | Touch arrived below it. Normal windows still had none: the break was now at `62059E`. |
| The same for `62059E` | Touch arrived in normal windows, Edge included (injected taps). |

`WindowFromPoint` does not show the problem: it returned the window below while that window got no touch.

## Ruled out

- Edge's profile, extensions and policies: a new, empty profile failed too.
- The touch driver: injected touch failed the same way.
- `ClickToDo.exe`, which has a cloaked, topmost, full-screen window: touch arrived below it.
- The edge strips, and the other hidden layers above `6907F0`. One is full-screen with `WS_EX_NOACTIVATE`, probably the search flip's cover.

## The trigger

The second time, at 18:54, it was live while it was measured. A 90 x 90 probe was tapped right below each layer:

| Hidden layer | Last used | Touch below it |
|---|---|---|
| Start, the splash, the charms bar | 18:52 | arrived |
| The Settings pane, the switcher, the switcher's menu | 18:46 | lost, only inside the layer's rectangle |

- So some places on the screen worked and others didn't: in a WebView2 app and in Edge only what lay under one of the three failed.
- The Search flip's cover (`WS_EX_NOACTIVATE`) was fine at 19:01 and took all touch at 19:04, without being shown in between. So layers go bad while they are hidden, and that style doesn't protect them.
- The one thing that metro11 does to all its hidden windows at once is the call above.

Reproduced with windows of a test program (not in the repo), taps lost:

| Done to a hidden window | Lost |
|---|---|
| Nothing | 0 of 22 |
| `WDA_NONE`, the layer of `ui.cpp` | 11 of 24 |
| `WDA_NONE`, the layer with `WS_EX_NOACTIVATE` | 9 of 12 |
| `WDA_NONE`, a plain Win32 popup | 2 of 12 |
| `WDA_NONE`, a plain Win32 popup without `WS_EX_TOOLWINDOW` | 8 of 12 |
| `WDA_EXCLUDEFROMCAPTURE`; a new size; a new place; another alpha; another extended style | 0 of 12 each |
| Excluded while shown, then hidden, with the reset before the hide or never | 0 of 12 each |

It doesn't happen every time: some runs with the call had no loss.

A tap within a frame or two of a hide can also be lost. That passes by itself and is something else.

## The fix

- `ui::OutOfPictures` excludes the windows that are on the screen and remembers them. `ui::BackInPictures` resets only those, and only while they are on the screen.
- A layer that was hidden meanwhile is reset by `Layer::Show`, once it is on the screen again. Until then it stays excluded, which does no harm.
- `EndSearchFlip` resets too, in case no picture came.

Tested with the sequence of a search from the charms: the bar is up, Search opens, the bar hides, the picture comes 30 ms later, with three more layers hidden already. Taps 40 ms, 0.4 s and 1.5 s after it, 25 runs of each code by turns:

| Code | Sequences | Taps lost |
|---|---|---|
| Before the fix | 50 | 150 of 150 |
| With the fix | 200 | 0 of 597 |

What clears the state, in the same test:

- Showing and hiding each bad layer once: 6 of 6 times. All of them, as one that stays bad still covers what lies below it.
- Ending the process: 6 of 6 times. So restarting metro11 helps, until the next search with a build from before the fix.

## A run without the fault proves little

After a restart of metro11, more than ten fast switches by touch did no harm, nor did searches, the Desktop tile and Edge. The call only hits windows that exist and are hidden when Search opens, and not every time; which of them it hits, and what lies below, decides whether anyone notices.

## If it comes back

Another program can cause it, or Windows in some other way. Which window it is:

1. `WindowFromPoint` doesn't tell. Lay a small topmost window of your own over the dead spot and tap it: touch arrives.
2. Move it down through the Z order, hidden windows included, one at a time, and tap after each. Touch stops arriving right below the window that takes it.
3. Look up that window's process. If it is another program's, ending or restarting that program should help.

Never call `SetWindowDisplayAffinity` for a hidden window of ours.

## Still to be tried by finger

L42 in `docs/checklists/robustness.md`.
