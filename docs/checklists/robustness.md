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
| A1 | First start: no `settings.json`; run `metro11.exe` | Tray icon. `autohide=1 left=0 right=0`. The backup holds the values from before. `settings.json` has `"mode":true`. The HKCU Run value `metro11` points at this exe. | pass 2026-12-09 (de089c8) |
| A2 | Tray > Exit Windows 8 mode | The values from before are back; no backup; `"mode":false`. A right-edge swipe opens Notification Center. | pass 2026-12-13 (ae14980, 9114206) |
| A3 | Tray > Enter Windows 8 mode | `autohide=1 left=0 right=0` again. | pass 2026-12-13 (ae14980, 9114206) |
| A4 | Tray > Quit | The values from before are back. No `metro11.exe` running. `"mode":true` is kept. | pass 2026-12-13 (ae14980) |
| A5 | Run `metro11.exe` twice | One tray icon; two processes (watchdog and app). | pass 2026-12-09 (de089c8) |
| A6 | Kill the app process | A new one within 2 s; the mode stays on; the backup still holds the values from before. | pass 2026-12-13 (9a7e68c): a new app 1 s after the kill |
| A7 | Suspend the app process | Within 20 s the log says it isn't responding, and a new app process runs. | pass 2026-12-13 (9a7e68c): killed and restarted 20 s after the suspend |
| A8 | Kill the app 3 times within 5 minutes | The notice. The values from before are back; `"mode":false`; no `metro11.exe` running. Started again: tray icon, mode off. | pass 2026-12-06 (9813414 and 9c42543); also when the restart itself fails |
| A9 | Restart Explorer: `taskkill /f /im explorer.exe`, then `explorer.exe` | The tray icon comes back; the taskbar still auto-hides. | pass 2026-12-13 (9a7e68c) |
| A10 | Sleep, then wake | Tray icon; `autohide=1 left=0 right=0`. | pass 2026-12-09 (de089c8) |
| A11 | Sign out, then sign in | metro11 starts by itself; the taskbar is auto-hidden from the start. In metro11.log there is no "the app crashed" line at the sign-out time. | pending: the user removed the dev-build autostart; run it with the Plan 6 package |
| A12 | After a Windows feature update, with metro11 quit | `system_check.exe` prints real values (no `?`), and `system_check.exe --flip` prints four ok lines. | pending: no update yet |
| M1 | Open Notepad | It opens maximized. | pass 2026-12-06 (32e6f89) |
| M2 | Notepad: wait 2 s, then restore down (the title-bar button) | Maximized again. | pass 2026-12-06 (32e6f89) |
| M3 | Win+Left on Notepad. Then drag Notepad by its title bar and drop it in the middle of the screen. | It stays snapped. After the drop, it is maximized. | pass 2026-12-06 (32e6f89) |
| M4 | Minimize Notepad (not snapped), then restore it from the taskbar | It stays minimized until restored, then comes back maximized. A snapped window comes back snapped. | pass 2026-12-06 (32e6f89) |
| M5 | Notepad: type text, close it ("Save changes?" prompt). Separately, open `winver`. | Neither the prompt nor About Windows is maximized. | pass 2026-12-09 (1efb3e5) |
| M6 | Edge: press F11 | Edge stays full screen. | pass 2026-12-06 (32e6f89) |
| M7 | Open Terminal as administrator | It is left as it is (Windows blocks us without the admin helper). | pass 2026-12-06 (32e6f89) |
| M8 | Click Notepad's restore-down button 4 times, about 1.5 s apart (not faster than 1 s; all four within 5 s) | The fourth restore sticks: metro11 gave up on that window. | pass 2026-12-06 (32e6f89) |
| M9 | Tray > Exit Windows 8 mode, then open a new Notepad window | Open windows stay maximized. The new one opens at its normal size. | pass 2026-12-06 (32e6f89) |
| M10 | Notepad: File > Open, then File > Save As; Edge: Settings > Downloads > Change (folder picker); open the Settings app | All three pickers open maximized, and so does Settings. | pass 2026-12-09 (1efb3e5) |
| M11 | Add `"notepad.exe"` to `maximizeExclusions` in `settings.json`, restart metro11, open Notepad and its File > Open | Neither is maximized by metro11. Note: a picker metro11 maximized before reopens maximized from Windows' own per-app dialog memory; restore it once and it remembers. | pass 2026-12-09 (1efb3e5) |

## Charms (plan 3)

Commands as in plan 3's tasks. To suspend or kill the app process, use `Get-CimInstance Win32_Process -Filter "Name='metro11.exe'"` to find the `--app` process. Suspend it with Sysinternals `pssuspend`, or with Resource Monitor (right-click, Suspend process).

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| C1 | Swipe in slowly from the right edge, let go a thumb's length in; then swipe in and back out | The bar follows the finger and the clock box fades in; the first stays open, the second slides back. | pass 2026-12-12 (ee63181); quick swipes fixed 2026-12-13 (9114206) |
| C2 | Win+C; Up/Down; Enter on Search. Win+C, Start. Win+C, Settings. | Windows Search; Windows' Start; our Settings pane. | pass 2026-12-12 (b2de5b3); Settings charm opens the pane 2026-12-13 (7db5a99) |
| C3 | With the bar, then the pane open: tap or click an app; Esc; a drag to the right | Each closes it; the tapped app gets the tap. | pass 2026-12-13 (b2de5b3, 7db5a99); refused state (Start open: Win+C, swipe, Win+I, then a tap outside) 2026-12-19 (73af61e) |
| C4 | Win+I; each quick button; About and its back arrow; "Change PC settings" | What plan 3, Task 9 lists. | pass 2026-12-13 (7db5a99; the kept pane 2b8cfa9) |
| C5 | Pane > Exit Windows 8 mode | The mode is off: values from before, `"mode":false`, no strips, Win+I opens Windows Settings. | pass 2026-12-13 (9114206) |
| C6 | Mouse or touchpad to a right corner, slide along the edge, move away; click a maximized app's close button in the corner | Hint, bar, gone; the close button works. | pass 2026-12-12 (59646bc) |
| C7 | Maximized Notepad with long text: drag its scrollbar's thumb by touch; click its arrow by touchpad on the last pixel column | The touchpad click scrolls. Touch can't drag Notepad's thin scrollbar hugging the edge (it sits under the 4 DIP strip; known and accepted [U], spec 9.3); a scrollbar with a margin to the edge drags by touch. | pass 2026-12-12 (6767900): touchpad clicks work; Notepad's thin edge scrollbar isn't touch-draggable (known, accepted [U]) |
| C8 | Park the mouse on the right edge, then swipe in twice by touch | The second swipe opens the bar. | pass 2026-12-12 (ee63181) |
| C9 | Rotate the screen; change the scale in Settings > Display; plug in a monitor if one is at hand | A new `edges: strip on` line each time; the bar opens at the right size on the monitor where it was invoked. | pass: rotation 2026-12-12 (ee63181); scale 125/150/125 2026-12-13 (9114206); no second monitor at hand |
| C10 | Settings > Bluetooth & devices > Touch: turn the edge swipes on while the mode is on, swipe, then turn them off again | On: `edges: ... no strips`, Windows' own panel opens. Off: our bar again. | pass 2026-12-13 (9a7e68c) |
| C11 | Restart Explorer with the mode on | Swipe, corners, Win+C and Win+I still work. | pass 2026-12-13 (9a7e68c) |
| C12 | Open the bar, then suspend the app process | Only the bar's area freezes; the rest of the screen works; typing works within a second; within 20 s a new app runs, with nothing of ours left on screen. | pass 2026-12-13 (9a7e68c): restarted after about 20 s, nothing left on screen; typing lagged 0.2-0.5 s per key while frozen (accepted) |
| C13 | Open the bar, sleep the PC with the power button, wake it | Nothing of ours left on screen; swipes work. | pass 2026-12-13 (9a7e68c) |
| C14 | Swipe the charms in while a video plays, and while a window is being dragged | The bar still follows the finger smoothly. | pass 2026-12-13 (9a7e68c) |
| C15 | Over an elevated app with focus: Win+C, then a touch swipe | Win+C goes to Windows (spec's known limit); the swipe opens the bar. | pass 2026-12-13 (9a7e68c) |
| C16 | `scripts/build.ps1 -Arch x64`; run `build\x64-debug\src\app\metro11.exe` (under emulation); Win+C and a swipe | As the ARM64 build. | pass 2026-12-13 (9a7e68c) |
| C17 | Power menu > Sleep | Screen off; Kernel-Power 506 with `Reason: SC_MONITORPOWER`; sign-in on waking. | pass 2026-12-13 (ff73053): Kernel-Power 506 "SC_MONITORPOWER", sign-in on waking |
| C18 | Power menu > Restart (last) | Windows restarts, installing pending updates as its own Restart does. | pending: run last; it ends the session |
| C19 | Power menu > Shut down (optional, last) | Windows shuts down, installing pending updates. | pending: optional, last |
| C20 | Tray > Side edge width: pick 2, then 4 DIP; the same in Settings > Options | Ticks follow; the log has "app: Side edge width N DIP" and new "edges: strip on" lines each time, for the left and the right edge; settings.json keeps "sideStripDip", and an old "rightStripDip" is taken over; swipes from both sides work at each width. | the right edge alone, as it was then: pass 2026-12-13 (74614c4) |
| C21 | Pane quick buttons: Volume, Screen, Wi-Fi, Keyboard; then Notifications and Change PC settings | The first four keep the pane under Windows' panel (Esc in that panel returns to the pane; a tap elsewhere closes both); Notifications and Change PC settings close the pane. | pass 2026-12-13 (2b8cfa9) |
| C22 | Press Win+Ctrl+Shift+B (Windows resets the graphics driver), then open the bar and the Settings pane | Both draw normally; the log may say "ui: the graphics device was lost; making a new one". | pass 2026-12-19 (73af61e): no "device was lost" line logged |
| C23 | Tray > Charms size: 100%, 120%, 140% | Each opening draws the bar, clock box, pane and menu at that size; settings.json keeps "charmsScale"; swipes and corners line up with the bar. | pass 2026-12-13 (d9c2f16, 9a7e68c) |
| C24 | Drag a window by its title bar into the top-right corner and let go there; drag a file into the bottom-right corner | No hint while dragging or right after letting go; moving out and back in shows it. | not run: the user saw no need (nobody drags into the top corner) |
| C25 | Open the bar: with Wi-Fi, with Wi-Fi off in Quick Settings, on a network that asks to sign in first; Battery percentage On, then the bar again; with the charger and without | The clock box has the time in the middle of its height, the day and the date, and the network's symbol: Wi-Fi, with an X, with a "!". The same symbol on the Settings charm's Wi-Fi button. The number stands below the battery, which has a bolt on the charger. | partly 2026-12-27 (6f38ee8), by hand (the user): the time, the date, the bolt on the charger, the number below the battery. Open: Wi-Fi off, a network that asks to sign in. |

## Start (plan 4a)

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| S1 | Win+C > Start charm | Start covers the screen, taskbar included: header, account, Power, Search, tiles with their apps' icons, names and colours. The groups slide in. The log says `start: open in N ms`, N under 100. | pass 2026-12-23 (95f4952), scripted: opens in 7-20 ms. By hand (the user, 2026-12-23): the motion is fine |
| S2 | Close Start each way: Esc; Start charm again; the corner tip again; tapping a tile; Alt+Tab; the Win key (Windows' Start opens) | Each closes it with the shrink-and-fade, and an old close never hides a newer opening (open again quickly). Esc and the toggles go back to the app from before. | pass 2026-12-23 (95f4952), scripted: Esc, Start charm, corner tip, a tile, and a quick reopen (abfa59b). By hand: Alt+Tab, the Win key |
| S3 | Open Windows' Start (Win), then click our corner tip; then tap outside | Our Start shows over or beside Windows' Start (the log may say "Windows refused it the keyboard"). Windows' Start closes at the next tap; ours stays. Esc closes ours. |  |
| S4 | Scroll: touch drag, flick, a tap on coasting tiles, mouse wheel, touchpad | Follows the finger; coasts and stops at the ends, names sharp; a tap stops it and launches nothing; a notch glides; the touchpad is smooth. A drag never launches a tile. | pass 2026-12-23 (58a897b), scripted with injected touch and wheel. By hand: how touch and the touchpad feel |
| S5 | Tap tiles: Edge (closed, then open), Notepad (open), Settings (open), File Explorer (open), Edge with an Edge PWA open, Desktop, then Start and Desktop again; a right click on a tile | Launches when closed; switches to the open window without a second copy; never the PWA for Edge; Desktop shows the desktop both times; the right click does nothing. | pass 2026-12-23 (95f4952), scripted: Settings launched, switched to and restored from minimized; Desktop twice; right click does nothing (58a897b). By hand (the user): Edge with the Outlook PWA open, File Explorer with a window open |
| S6 | Keyboard on Start: arrows, Enter, Esc | A white frame moves to the nearest tile and scrolls into view; Enter launches; Esc goes back. | pass 2026-12-23 (95f4952), scripted: arrows and the frame, Esc. By hand: Enter |
| S7 | Top right: Search; Power (Esc, then a tap outside); the account's Lock | Windows Search opens; the menu flies in below the button and closes; Lock locks, and nothing of ours is left after signing in. | pass 2026-12-23 (95f4952), scripted: Power and account menus, Esc. By hand (the user): Search, Lock |
| S8 | Win+I > Personalize: background, accent, wallpaper; reopen Start; restart metro11 | Start follows at once and after a restart; the wallpaper is sharp under a tint. | pass 2026-12-23 (95f4952), scripted: background, accent, wallpaper, reopening Start. By hand: a restart of metro11 keeps them |
| S9 | Tray > Start size: 80%, 100%, 120%, 140% | Start reopens at each size; text stays sharp; the charms keep their own size. | pass 2026-12-23 (95f4952), scripted: 100%, 120%, 140% through settings.json. By hand (the user): the tray menu; 80% 2026-12-27 (1dd1b92) |
| S10 | Bottom-left corner: the mouse to the pixel, click; again over Start; a drag into it; touch | The tip shows above the taskbar and opens Start, then goes back. No tip mid-drag or for touch, and nothing is blocked before it shows. | 95f4952: the tip took clicks but drew nothing; fixed in d06a2f7. Show, hide, click, held button and touch pass, scripted. By hand (the user): visible; it became as tall as the taskbar, with a shine (5d388f5), and is fine so |
| S11 | Start open, then suspend the app process | The watchdog kills it about 2–3 s later ("with Start open"), and a new app starts with the mode on. With Start closed: about 10–20 s. | pass 2026-12-23 (95f4952), scripted: killed 2.6 s after the suspend with Start open; 17.5 s with Start closed (f74e39a) |
| S12 | Start open (wallpaper on), then rotate the screen both ways; change the scale in Settings, then open Start | Start stays open and fits the new shape, with rows by the new height and the picture undistorted; it opens right at the new scale. | pass 2026-12-23 (95f4952), scripted: Start stays through a simulated display change, also with a menu or the pane open. By hand (the user): a real rotation. Not tried: a scale change |
| S13 | Start open, then sleep the PC with the power button, wake and sign in | Nothing of ours is left on screen; Start opens normally after. | pass 2026-12-23 (d06a2f7), by hand (the user) |
| S14 | Start open, then the Settings charm > Exit Windows 8 mode | Start closes with the mode. |  |
| S15 | Start open, then restart Explorer | Start keeps working or closes cleanly; the next opening works. | pass 2026-12-23 (d06a2f7): Start closed at once, the app kept running, the taskbar stayed on auto-hide, Start opened again |
| S16 | With the user's agreement, move `start.json` away, restart metro11, open Start | The first-run pins of the apps that exist, then Desktop; `start.json` is written. Put the user's file back. | pass 2026-12-23 (95f4952), scripted, on a copy of the data folder; the real first run wrote 8 tiles (847c8fb) |
| S17 | Write `{broken` into `start.json`, restart metro11 | `start.json.bad` appears; Start shows the first-run pins. | pass 2026-12-23 (95f4952), scripted, on a copy of the data folder |
| S18 | Start `metro11.exe --signin` by hand | Start opens once the desktop is ready; a crash-restart doesn't open it again. | pass 2026-12-23 (95f4952), scripted: 2.4 s after starting; not after a crash; no Run entry made |
| S19 | Over an elevated window: tap its app's tile | It comes forward, or Windows refuses; nothing hangs and nothing starts elevated. |  |
| S20 | x64 build under emulation: S1, S4, S5 | The same. |  |
| S22 | Over Start: Win+C, then tap Start beside the bar; Win+I, then tap Start beside the pane | The bar or pane closes; Start stays, and gets the tap. | partly 2026-12-23 (95f4952), scripted: the bar, by tap and by right click. By hand: the pane |
| S23 | Over Start: Win+I > Volume, then Esc; again, then Alt+Tab to an app | Start stays under the pane and Quick Settings; the Alt+Tab closes everything of ours. | partly 2026-12-23 (abfa59b), scripted: Volume, then Esc. By hand: Alt+Tab |
| S24 | Snap two apps side by side, then open each from its tile, from All Apps and from Search over Start; the same with one that was snapped and then minimized, and with one that keeps its last place when it is closed and started again; an excluded app that is snapped | It comes maximized, and the flip never shows it as a half. The excluded one stays a half. |  |
| S25 | The Search button at Start's top right, by touch and by mouse, on Start, on All Apps and zoomed out; then Esc; again, and open a result; again, and press the button (or Start beside it) while Search is open | Start stays under Search as it was, as with the charm. Esc brings it back with the keyboard; the result comes up behind the flip. The second press leaves Start open, with Search open again or closed. |  |
| S21 | Account menu > Sign out (last, only with the user's consent: it ends the session) | Windows signs out; the next sign-in finds the mode's settings in place. | not run: the user said no |

## Customizing Start (plan 4b)

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| E1 | Hold a tile, right-click a tile, Menu key on a framed tile; then tap another tile | The same menu at the tile, fully on screen at 100%, 120% and 140%. Nothing launches; the tap only closes the menu. | partly 2026-12-23 (4b108ed), by hand (the user): hold, right click, and the tap beside the menu. Open: the Menu key; 120% and 140% |
| E2 | Each size on a medium tile, then restart metro11 | It takes the size, the others slide; the size stays after the restart. | partly 2026-12-23 (f188889, 4b108ed), by hand (the user): the sizes; the layout stayed after a restart |
| E3 | "Always open a new window" on File Explorer: on, tap twice; off, tap | Two windows; then the open one comes forward. Other tiles aren't affected. | pass 2026-12-23 (4b108ed), by hand (the user) |
| E4 | Unpin a tile; unpin a group's last tile | It goes; the empty group goes with it. | partly 2026-12-23 (f188889), by hand (the user): a tile. A group's last tile: by unit test only |
| E5 | Drag a tile: within a group, to another, between two groups, past the last; by finger and mouse; hold until the menu opens and move on without lifting; rest the mouse for a second in mid-drag | What is under the finger stays there during the drag; it lands where it showed and the gaps close; between groups a new one appears; saved after a restart. The tile stays lifted while the pointer rests. | pass 2026-12-23 (c0243e7), by hand (the user): by finger and mouse, saved after a restart |
| E6 | Drag to the screen's edge with more groups than fit | Start scrolls; the drop lands there. | open: not reported by itself |
| E7 | In mid-drag: Esc; Start charm; Alt+Tab; rotate the screen | The tile is back at its old place; `start.json` is unchanged. | partly 2026-12-23 (4b108ed), by hand (the user): Esc and Alt+Tab. The Start charm and rotating: in a test harness only |
| E8 | Pinch, Ctrl + wheel, the "-" button; tap a group; Esc; tap a group far to the right; pinch on the touchpad | Follows the fingers; the group comes into view; Esc zooms in, the next one closes Start. No jump at the start or the end; the names are sharp at 100%, 120% and 140%. | pass 2026-12-23 (c0243e7), by hand (the user): "very smooth", also a group far to the right. Open: the touchpad |
| E9 | Zoomed out: drag a group; hold it > Name group; name one with the touch keyboard and with a hardware keyboard, also in another input language; an empty name; Esc at each step | It moves; the name shows in both views. Windows' touch keyboard closes neither the name box nor Start. | partly 2026-12-23 (c0243e7), by hand (the user): moving; naming with the touch keyboard, selecting text. Open: a hardware keyboard, another input language |
| E10 | Export, unpin a few tiles, import; in the file window: click, scroll and open a folder, by mouse and by touch | The file windows open maximized. The layout is back, icons included, without a second of blank tiles; `start.json.bak` holds the one before the import. The window opens in front and takes both. | pass 2026-12-23 (c0243e7), by hand (the user): the file window is maximized, the layout came back, `.bak` was written |
| E11 | Import a text file that isn't a layout | A notice; nothing changes. | not run on the device: the user skipped it. In a test harness: the notice, and nothing changes |
| E12 | A tile of an uninstalled app between two others; move its neighbours; reinstall the app | Its tile is back among the same neighbours. | not run: by unit test only |
| E13 | Suspend the app process in mid-drag | The watchdog clears it in about 3 s; `start.json` is whole. | open |
| E14 | Tray > Import, then open Start over the file window, then Alt+Tab to it; exit the mode and open the tray menu | Start closes and the file window is usable. Export and Import are grey with the mode off. | partly 2026-12-23 (4b108ed), by hand (the user): grey with the mode off. Open: Start over the file window |
| E15 | Tap the tile of an open app: Edge, File Explorer, a Store app; once more after the Desktop tile (all minimized); double-tap one | The tile flips to the app's window as it is, which covers the card all the way, and nothing jumps when the flip ends. No yellow border. After the Desktop tile: the window, or the logo if the picture came too late. | pass 2026-12-23 (4b108ed), by hand (the user): Edge, File Explorer, Store apps; minimized ones too |
| E16 | Tap the tiles of two open apps in quick succession; Esc and Win+C in mid-flip; an app that isn't running | The last one wins; Esc and the charms work as when an app starts; a starting app still flips to its logo. | partly 2026-12-23 (4b108ed), by hand (the user): several open apps in quick succession, a starting app. Open: Esc and Win+C in mid-flip |

## All Apps (plan 4c)

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| L1 | Swipe up slowly, quickly, half way and back; the arrows; Ctrl + Tab | The page follows the finger, and settles without a jump. |  |
| L2 | Swipe up at once after opening Start; once more within 5 s of starting metro11 | All Apps is there, complete, without a hitch. Just after the start icons may still be missing; they come by themselves within about 10 s. |  |
| L3 | Scroll All Apps from end to end | Smooth; headings and names sharp at 100%, 120% and 140%; every app of Windows' own list is there. |  |
| L4 | Tap an app that is closed, one that is open, one that is minimized | As from a tile: it flips from its icon. |  |
| L5 | Pin an app; back to Start; restart metro11 | A medium tile at the end; still there after the restart. |  |
| L6 | Unpin it from All Apps | Its tile is gone; an empty group goes with it. |  |
| L7 | Uninstall, on a Store app and on a desktop app | Windows' page for it, or the list of apps. |  |
| L8 | Open file location; Run as administrator, with Yes and with No | Its folder with the file marked; Windows' question comes to the front, not as a blinking taskbar button; No leaves Start open as it was. A web address or a document has neither item. | 2026-12-24 (19de1e7): Run as administrator FAILED: OneDrive's add-on hung in the menu of a program inside the OneDrive folder, and every later request was refused; the folder opened, but seen opening and then maximized. Both changed; 2026-12-24 (144ae4f), by hand (the user): both work; after "No" Start closed (the app from before comes forward a few ms before the answer). Pass 2026-12-24 (9449b7a), by hand (the user): it stays |
| L9 | Install an app from the Store and one with a setup program; open Start twice | "2 new apps installed"; both have NEW; opening one leaves "1 new app installed". |  |
| L10 | Update a Store app | It isn't NEW, and keeps its place by date. (A setup program that makes a new shortcut can move its app by date.) |  |
| L11 | By date, by name; restart metro11 | The order changes at once and is remembered. | partly 2026-12-24 (19de1e7): by date, seen in the log. Open: by name, restart |
| L12 | Pinch, tap a letter; the same by wheel, key and "-" | The heading is at the left margin. |  |
| L13 | Type "Calculator" fast on Start, and on All Apps | Windows Search shows all of it, in order; no screenshot tool. | partly 2026-12-23 (27bb2a6), by hand (the user): Start, "works perfectly". Open: All Apps |
| L14 | In mid-swipe and on All Apps: Win+C, Alt+Tab, rotate the screen, exit the mode | As on Start; nothing is left on the screen; the next opening shows the tiles. |  |
| L15 | Suspend the app process on All Apps | The watchdog clears it in about 3 s. |  |
| L16 | Plan 4b's E1, E5, E8 and E15 once more | As before. |  |
| L17 | Sign in to Windows; again, and before Start opens by itself, open it with the Win key and start an app from it | Start opens once, with its icons, and not over that app. (One started from elsewhere is covered: accepted.) |  |
| L18 | The first typing after a restart of Windows; a word with S; a space; another input language; the touch keyboard; Esc in Search | Search shows all of it. If the log says "dropped (another program came in front)", the 300 ms are too short. |  |
| L19 | Over Start: Open file location of an app whose file is gone; pin with Start full; Run as administrator twice | A notice each time, seen over the full-screen Start, not only in the notification centre. |  |
| L20 | Run as administrator: tap Start beside the question; open another menu before it comes; exit the mode while it is open | The question stays in front and can be answered; after Yes the app is in front. |  |
| L21 | Tap apps in All Apps and tiles on Start, about ten each | The flip starts without a wait, and its icon is sharp until it is edge-on. |  |
| L22 | Close from All Apps, in mid-swipe, and with the letters showing | The page shrinks as Start does; nothing of the other page shows. |  |
| L23 | Two fingers, one of them on a button; double-tap a menu item, and Name group; tap a letter and touch elsewhere at once | No app opens and no button acts; the letter's heading stays. |  |
| L24 | Arrow keys and the Menu key on the rows, then the wheel | The frame moves and scrolls into view; the wheel drops it. |  |
| L25 | With All Apps, then with the letters showing: another accent, wallpaper, scale; rotate; sleep and wake; a second monitor with another scale | Everything is redrawn, sharp, in the same place. |  |
| L26 | Drag a tile, and zoomed out a group, to the top edge | The tile passes above the header, the group below it; both can be dropped. |  |
| L27 | Memory of the app process with 188 tiles, after opening Start and scrolling All Apps to its end | Compare with 182-183 MB before this plan. | 2026-12-24 (19de1e7): 153 MB |
| L28 | The arrows at the bottom left, on both pages, with and without "N new apps installed" | They look and sit as in Windows 8.1: a thin ring, a bold arrow, as far from the bottom as in its screenshots. | pass 2026-12-24 (144ae4f), by hand (the user) |
| L29 | The menu of a tile: a desktop app, a Store app, the Desktop tile | Uninstall for both apps; Open file location and Run as administrator for the desktop app; none for Desktop. | pass 2026-12-24 (144ae4f), by hand (the user) |
| L30 | Open file location and Uninstall, from a tile and from All Apps; again with File Explorer open already; Esc during the flip | The tile or the icon flips; File Explorer or Settings is there, maximized, when the splash goes. | partly 2026-12-24 (144ae4f), by hand (the user): works. An open File Explorer window shows as its icon, not its picture: accepted. Open: Esc |
| L31 | Run as administrator on a program inside the OneDrive folder, then on another one | Windows asks for each. | pass 2026-12-24 (144ae4f), by hand (the user). Windows' own programs (Disk Cleanup, Defragment) start without a question |
| L32 | Open 4K Video Downloader+ (it makes its own window smaller) | It is maximized, at the latest after a second or two. | pass 2026-12-24 (144ae4f), by hand (the user) |
| L33 | Open the touch keyboard in maximized desktop apps; let the taskbar hide and show; rotate | No window flickers or changes its size by itself afterwards. | partly 2026-12-24 (144ae4f), by hand (the user): the touch keyboard. Open: the taskbar, rotate |
| L34 | Power, on Start and in the charms: Hibernate | It is there if Windows' own menu has it. The PC hibernates; after waking nothing of ours is on the screen and everything works. | pass 2026-12-24 (9449b7a), by hand (the user) |
| L35 | On Start: type a word, then Esc; Win + S, then Esc; type a word and open a result; a tap on Start with Search open | Start stays under Search and has the keyboard again after Esc. The result opens behind the flip: its window isn't seen before it fills the screen. Windows shows its taskbar over Start while Search is open (known; design 9.2). | pass, 2026-12-24 (Calculator and a desktop app); open: an app that starts slowly |
| L36 | With the Search look mod: open Search over an app and over Start; tap the magnifier with a result selected | The pane slides in from the right, down to the bottom. Before typing it lists what was used last. The magnifier opens the selected result, as Enter does. | pass 2026-12-24, by hand (the user); open: the magnifier, no tap of it is in the log |
| L37 | Leave the mode from the tray, open Search; enter it again, open Search; change Start's colours or the charms' size, open Search | Windows' own look without the mode; the pane with it, in the new colours and size. | pass 2026-12-24, by hand (the user): the mode, Start's colours; open: the charms' size |
| L38 | With the Search look mod: open Windows' own Start (mode off) and look at its search box, then type there | The box is where Windows has it. | pass 2026-12-24, by hand (the user) |
| L39 | Start metro11 from a folder window, close that window, open Start, type a word, press Esc; again with Win + S instead of Esc | Start is there again, whatever window Windows brings forward. No app flips open. | open: Esc brings Start back (the user, 2026-12-24), but Windows did that by itself |
| L40 | With the Search look mod: hold a finger still on a result for 1.5 s, then lift it; drag a result with the mouse | The menu opens as the finger lifts, and Search reacts afterwards. The mouse still drags. | pass 2026-12-26, scripted (injected touch) and by hand (the user); open: the mouse's drag |
| L41 | With Start closed, also with Search opened from the charms: open a result; Open file location and Uninstall from a result's menu; Esc; a tap outside; Run as administrator | What opens comes up behind the flip, and its window isn't seen before. After Esc or a tap outside there is no flip, and no still picture stays. Windows' question shows, and no flip follows. | pass 2026-12-26, by hand (the user): File Explorer, Settings and Chrome in the log, and Run as administrator; open: a second display, an app that takes longer than `kCoverLimitMs` (flip_limits.h) |
| L42 | Open and close by touch the switcher, the pane and Start (tap an app's tile). Open Search and press Esc, from the charms and with Win + S. Wait 2 s, then tap at the left edge, in the middle and at the right edge of Edge and of a WebView2 app | Every tap works, and a pinch too: no hidden window of ours takes the touch (docs/hidden-layer-touch-findings.md). |  |

## Switcher and snapping (plan 5)

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| W1 | Swipe in from the left: slowly, and let go past 80 DIP; a quick flick; several within 3 s | The window from before follows the finger and comes to the front, maximized. Each next swipe goes further back. | pass 2026-12-26 (98d13f9), by hand (the user). A minimized app's picture blinks for about a frame as it lands: accepted |
| W2 | The same over Start; and after Search over Start was closed with Esc | Start closes, the app comes. | partly 2026-12-26 (98d13f9), by hand (the user): over Start. Open: after Search |
| W3 | Swipe in, let go short of 80 DIP without turning back | The picture slides out again; nothing has changed. |  |
| W4 | Swipe in, turn back slowly, out again, in again; let go near the edge, and further in | The strip slides in with the finger, the nearer the more, and out again. Let go nearer than 80 DIP it opens, further in the window comes. | pass 2026-12-26 (1a2598c), by hand (the user) |
| W5 | Swipe in, rest for half a second, then let go at the left, in the middle, at the right; rest, then go back to the edge | An outline shows where it goes: a half, or all of the screen. After the rest there is the outline from 80 DIP on, and nearer the strip, never both. Letting go does what shows. |  |
| W6 | The strip's looks, beside a picture of Windows 8 | Pictures, gaps, bands and names as there. | pass 2026-12-26 (1a2598c), by hand (the user); the names were 13 then, now 12 as in Windows 8 |
| W7 | In the strip: tap a picture; Start; outside it; Esc. Scroll by finger, wheel and touchpad | The window comes; Start opens; the strip closes. The list runs out smoothly, the names stay on their pictures, Start stays in its place. |  |
| W8 | Drag a picture out of the strip, by finger and by mouse: to the left beside it, the middle, the right; back onto it; Esc | An outline shows where it goes; over the strip there is none, and nothing changes there or with Esc. | partly 2026-12-26 (8376f44), by hand (the user): snapping by drag, finger or mouse not noted. Open: the middle, back onto it, Esc |
| W9 | Hold a picture, right-click one: Snap left, Snap right, Close | It snaps; Close asks the app, and its picture goes once the app has. | partly 2026-12-26 (7b6bbef: Close by mouse; 8376f44: snapping), by hand (the user). Open: holding with a finger. A double tap on Close reaches the app behind: accepted |
| W10 | With two apps side by side, put a third one on one side | It takes that one's place, and the other one stays. | pass 2026-12-26 (8376f44), by hand (the user) |
| W11 | With two apps side by side: swipe, the top-left corner, the strip; Win+Tab; drop a third one in the middle | Swipe and corner skip the one in sight, the strip has it. Win+Tab is Windows' own. In the middle it covers both. | partly 2026-12-26 (7b6bbef), by hand (the user): the one in sight is skipped. Open: that the strip has it, Win+Tab, the middle |
| W12 | The same with an app that can't be as narrow as a half, so that the two overlap | Both still count as in sight. |  |
| W13 | Mouse into the top-left corner; click, several times; slide down; move away | The window from before shows, each click goes there and further back; the strip opens; it goes with the cursor. | pass 2026-12-26 (7b6bbef), by hand (the user) |
| W14 | Leave the mouse in that corner for a minute; meanwhile let the title change, open another app | The picture follows within 0.3 s. metro11 takes next to no processor time. |  |
| W15 | The strip open, the mouse at the bottom edge | Start's button lies over the taskbar that comes up. | pass 2026-12-26 (7b6bbef), by hand (the user) |
| W16 | Swipe down from the top edge over a maximized app; let go at the left, in the middle, at the right; before 120 DIP; back at the edge | It shrinks under the finger without a jump, and the app's own window doesn't move. It goes where the outline is; without one it goes back as it was. | pass 2026-12-26 (1a2598c), by hand (the user) |
| W17 | The same with two apps side by side, over each of them, also the one not in use | The one under the finger comes along. In the middle it is maximized, on the other side it takes that place, before 120 DIP it stays snapped. |  |
| W18 | Begin a swipe in each top corner; tap at the top rim; drag along it | The sides have the corners. A tap or a drag along the edge does nothing. |  |
| W19 | Rest a thumb on the left or right edge, or a palm on the screen, and swipe from the top and from the other side | The swipe works. If the swiping finger itself turns into a palm, it ends and nothing snaps. |  |
| W20 | Portrait, both ways round, and upside down: W1, W4, W5, W8, W9, W16 | The same; windows snap to the top and the bottom half. | partly 2026-12-26 (1a2598c), by hand (the user): portrait "works great", the top edge too, with the left and the right half. 2026-12-27 (adc95d5): top and bottom work too. Open: the other way round, upside down, W5 in both |
| W21 | Switcher size 120% and 140%: W4 to W9, W13 | Strip, menu and the corner's picture have that size, sharp. |  |
| W22 | Charms > Settings > Options: each size, the right edge's width, export and import, Quit; with a light and a dark accent | Each choice applies at once and the page stays open; the tray menu shows the same. The chosen button can be read. |  |
| W23 | 30 windows open: swipe, open the strip, scroll to its end and back | Smooth, and each picture is there. | open: with 12 at most so far |
| W24 | Suspend an app's process: swipe to it, open the strip, drag it out, close it | Its picture shows. metro11 goes on working, whatever the app does. |  |
| W25 | An app closes under the finger: in a swipe, in the strip, dragged out, from the top edge | Its picture goes, nothing stays on the screen, and letting go does nothing. |  |
| W26 | An app that runs as administrator: swipe, snap, Close | It comes forward. It can't be snapped or closed: a notice, once for each. | partly, in a trial program (Task 2): it comes forward, it can't be snapped. Open: in metro11 |
| W27 | An app with a dialog open; a minimized one; one of a fixed size | The dialog comes with its app; the minimized one comes back maximized; the first and the last have no Snap, and no half as an outline. |  |
| W28 | A window that Windows keeps out of pictures (a password manager, a protected video) | Its picture is black or empty; all else works. |  |
| W29 | In mid-swipe from the left and from the top: a second finger, Win+L, Win+C, rotate, exit the mode, a window that takes the foreground | Nothing stays on the screen, also after unlocking, and no window has moved or snapped. |  |
| W30 | With the strip, its menu, the corner's picture, the pane or a flip from Search open: rotate; Win+L; exit the mode; restart Explorer; Lock and Sleep in the Power menu | Everything of ours goes at once. Only Start stays as the display changes. |  |
| W31 | Swipe from the left and from the top while the taskbar, Search, the charms, the pane, a starting app's splash or a menu is open, and on the lock screen | From the left: charms, pane and menu close, over a splash nothing happens. From the top: only over an app that is in front. |  |
| W32 | Swipe, close the strip and swipe again at once; drop one app and take the next while the first one lands | Each one counts, without a hitch. |  |
| W33 | Hold Shift, Ctrl or Win as a window is dropped at a side, and let go | It snaps once the key is up, or stays maximized with a notice. Windows' Start never opens, and Win is never left down. |  |
| W34 | Mouse, touchpad and pen: click and drag at the left and the top edge, also a file and a browser tab | It always reaches the app. |  |
| W35 | A second monitor, beside, above and with another scale | The strip lists the windows of all; every corner works on each monitor, also with a monitor beyond it, and so does sliding on along that edge. |  |
| W36 | L42 once more, also after a swipe, a drag out of the strip and one from the top edge | Every tap works, a pinch too, also at the top edge. |  |
| W37 | In portrait, to the top and to the bottom, ten times each: an app that is maximized, one from the other half, a minimized one. By a swipe that rests, out of the strip, by its menu (Snap top, Snap bottom) and from the top edge | The outline marks all of that half, on behind the strip. To the bottom, the app itself may show at the top for a moment, its picture goes straight down. No menu of the app opens, nor Start, and neither Win nor Alt is left down (type a letter). If it stays at the top: a notice, and the log says why. | partly 2026-12-27 (adc95d5), by hand (the user): "Everything works great!"; to the bottom 3 of 3, once to the top nothing came of the keys (W39). Open: ten of each, a minimized one |
| W38 | The same with the touch keyboard up; with an app that can't be as low as a half, alone and with another one at the top; with one app at the top and one at the bottom, then a third one onto each | It ends at the lower edge, or above the keyboard, and its picture with it. An app that is too high reaches over the middle, and both count as in sight. The one in the other half stays. |  |
| W39 | Snap an app, and while Snap Assist offers others for the other half, snap another app there or on the same half: ten times, in landscape and in portrait, to each half | Each ends where the outline was, at the latest after a second. If one fails, a notice says so, after 2.5 s at the latest: earlier if another app came to the front, the app wasn't maximized within 0.5 s, or a key was held. Snap Assist goes when the second app comes. If the log has "second try", it says what of Windows' own was on the screen, and "snapped ... at the second try" or why not. |  |
| W40 | Corner size: 12, 24, 36, 48 DIP; at each, push the mouse into a corner between two monitors, quickly and slowly, and across the edge below it; drag a window through the corner | The cursor stops in the corner and its hint shows; below it, it passes. The drag passes everywhere. |  |
| W41 | On the second monitor, with an app of the first one: the corner's picture, the strip, the swipe, its menu (Snap left, Snap right), a drop at each side; an app that is maximized, minimized, snapped there, of a fixed size, run as administrator, a full-screen video | It opens on the second monitor, as the outline showed, and stays there after it is minimized and restored. The administrator's and the video stay where they are. |  |
| W42 | From the charms on the second monitor: Search, Notifications, Settings > Volume and Wi-Fi; type on Start there, open an app from Search; then Win+S, Win+N and Win+A, and the same charms on the first one; exit the mode with Search open there | Each opens on the monitor of the charms, whole and in its usual place (but on a less tall monitor, Notification Center's lowest row is cut off); the app flips open there. By Windows' own keys, and after the mode, they are on the main one again. |  |

## Without the taskbar (plan 5b)

T1 to T12 with the taskbar as usual, the others with "Hide the taskbar" on.

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| T1 | Open the charms; each of the five by tap, by click and by keys; hold Start, by finger and by mouse | Search, Notifications, Start, Keyboard, Settings. Held, Start opens Click to Do. |  |
| T2 | Mouse to a right corner, then point at a charm; the same after a restart of Explorer | The bar turns solid and shows the names. | pass 2026-12-27 (4bd985c), by hand (the user) |
| T3 | The Keyboard charm over an app and over Start; Notifications over Start, closed by Esc, by a swipe, by a tap beside it; a banner tapped over Start | The touch keyboard comes and goes. Start stays under both, or makes way for what the banner opens. |  |
| T4 | With the bar open, an icon's tap, double tap and hold, by finger; click, double click and right-click, by mouse; rest the mouse on one | What the program does with it in the taskbar, near the icon; its text shows. | partly 2026-12-27 (24334c3), by hand (the user): "works great" |
| T5 | The mouse away from the bar; onto the icons; off them; a click elsewhere; a key | The clock and the icons stay 2 s, as long as the mouse is on them, and half a second after. A click or a key closes them at once. |  |
| T6 | Icons that come, change and go while the box is open: start and quit programs with one | The box follows, and a tap never reaches the wrong program. |  |
| T7 | With Start open, an icon whose window isn't above other windows (OneDrive); one whose menu opens an app or the browser; one that draws its own menu; a menu closed with Esc, then a key | Start goes and the window shows; the app or browser ends up in front; the menu stays open over Start; the key reaches Start. | partly 2026-12-27 (3b9f72b), by hand (the user): OneDrive's list; until d005d95 Start stayed over it, as Windows told of it 5 s late |
| T8 | The icon of a program that runs as administrator | It reacts, or nothing happens. metro11 goes on working. |  |
| T9 | Restart Explorer: with the bar open, with it closed; five times in a row | metro11's icon is back, once. The programs' icons are back beside the clock within a few seconds, and in the taskbar too. | partly 2026-12-27 (24334c3), by hand (the user): once |
| T10 | Suspend Explorer for ten seconds, then let it go on; meanwhile start a program with an icon | metro11 goes on working. The icon comes, in both places. |  |
| T11 | Win; Win again; twice quickly; left and right; held for a second; with E, D, L, Tab, Shift+S, C and I; Win, then type at once | Start, and back to the app. Held, it is Windows'. The combinations do what they did, and no Start opens after them. No letter is lost, and no key stays down. | partly 2026-12-27 (24334c3), by hand (the user): "everything else is great" |
| T12 | Win with Search, Quick Settings, Windows' own Start, the switcher, a menu, a starting app's splash or an administrator's window in front; while a tile is dragged; on the lock screen | Over Start, Search goes and Start stays. Windows' Start closes. With an administrator's window in front, Windows' Start opens. Never a Start that covers an app that has just opened. |  |
| T13 | Switch "Hide the taskbar" on and off, in the tray menu and in Settings > Options | It goes at once on all displays, also with the mouse at the bottom edge. Off, it is back, with auto-hide as before. | pass 2026-12-27 (aa62a38), by hand (the user), and measured. One display |
| T14 | Hidden: exit the mode; Quit from the page and from the tray menu; sign out and in | It is back at once, as it was before the mode, also if it wasn't on auto-hide then. After signing in it is hidden again. | partly 2026-12-27 (aa62a38), by hand (the user), and measured: exit, Quit and a new start. Open: signing out and in |
| T15 | Hidden: kill the app once; three times within 5 minutes | Hidden still, or again, after the first. After the third it is back, with the notice. |  |
| T16 | Hidden: restart Explorer; then quit metro11 | It goes again at once, the icons come back; after Quit it is there. |  |
| T17 | Hidden: Win+L and back, sleep and wake, a UAC question, rotate, another scale, another display plugged in and out | It stays hidden, or shows for a moment at most. | partly 2026-12-27 (3b9f72b), by hand (the user): Win+L and back |
| T18 | Hidden: a maximized app; snap two; Volume, Wi-Fi, Second screen, the language, Notifications, Click to Do | They reach the lower edge. Each of Windows' panels opens and closes. |  |
| T19 | Hidden: a program blinks while another one is in front (`FlashWindowEx`); tap its sign; again, and send the sign away; again | The sign shows for 5 s, and a tap opens the program. The name's band in the strip is coloured until the program was in front. Once sent away, no new sign until then. | pass 2026-12-27 (3b9f72b), by hand (the user) |
| T20 | The same while nobody uses the PC; over a full-screen video; with the program snapped beside the one in front; over Start, then close Start onto a maximized app | The 5 s begin with the next touch. No sign over the video, nor for the one in sight, only the mark. The sign stays as Start closes. |  |
| T21 | Two displays; portrait; the charms at 140%: T4, T13, T19 | The icons lie above the clock where there is no room beside it. The sign shows on the display in use. |  |
| T22 | Hidden, and then not: exit the mode and enter it again from the tray icon's menu; open Volume, Second screen and Search, and close them | All programs' icons are beside the clock, a second or two after the panel has gone; after many panels within 10 minutes it can take up to 5 minutes for one that came meanwhile. | 1dd1b92: 3 of 8 after entering from the menu. pass 2026-12-27 (aa62a38): all 8 (the user, and the log) |

## Notifications on the tiles (plan 5c)

| # | Do | Expect | Result |
| --- | --- | --- | --- |
| N1 | Open Start with notifications of several apps in Notification Center; watch it for a minute | Each tile shows its app's one after the other and then its icon, 6 s each, at a moment of its own; the number is at the bottom right. Nothing stutters, also while Start opens and scrolls. | pass 2026-12-27 (1d5b9a4), by hand (the user) |
| N2 | A new one comes while Start is open; the same with a finger resting on the screen | It slides in at once; with the finger, about half a second after that is lifted. | pass 2026-12-27 (1d5b9a4), by hand (the user) |
| N3 | Tap a tile while it shows a notification; look at a small tile | The app opens. The small one has only the number. | pass 2026-12-27 (1d5b9a4), by hand (the user) |
| N4 | Hold such a tile, right-click it: tap a notification | The menu has all of the app's at the top. The tile flips and the app opens, at that notification if the app can. It is gone from the tile and from Notification Center. |  |
| N5 | An X in the menu, several one after the other, the last one | That one goes, the menu stays; nothing is opened by a quick second tap. It is gone in Notification Center too. |  |
| N6 | "Clear notifications"; "Turn live tile off", and on again | Only that app's go, also in Notification Center. Off, the tile has icon and name, also after a restart of metro11; its menu has no notifications. |  |
| N7 | An app with 20: scroll its part of the menu by finger, wheel, touchpad and Up/Down; Delete; Enter | It scrolls and chooses nothing; Delete is the X, Enter opens. |  |
| N8 | The menu in portrait, and at Start size 80% and 140% | It is whole on the screen, and its lowest items can be reached. |  |
| N9 | Dismiss one in Notification Center, then open Start; the same with Start open | It is gone from its tile at that tile's next face, after 6 s at the latest. |  |
| N10 | Switch "Notifications" off for an app in Windows' Settings; switch "Notification access" off under Privacy | The app's tile gets no new ones; with access off no tile shows any. |  |
| N11 | An app that isn't running, one that is open, one in the tray: open one of its notifications | The app comes to the front each time, and isn't started twice. | partly 2026-12-27 (f5d5969), in a trial program: all apps tried came to the front |
| N12 | An hour with Start closed; Start open for ten minutes | Closed, metro11 reads no notification. Open, it uses little of a processor core, and its memory doesn't grow. |  |
