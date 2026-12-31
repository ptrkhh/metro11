# metro11 design: Windows 8.1 touch UI on Windows 11

Date: 2026-12-05. Status: approved by the user on 2026-12-05.

**Who decided what.** Each statement carries a tag:

- **[U]** The user decided it.
- **[P]** Claude proposed it in conversation; the user saw it and did not object.
- **[C]** Claude's call in this document, not yet discussed. The user should check these.

Note for the builder: the user asked to be asked, not assumed. If this document leaves open something that changes what the user sees or does, ask the user. What section 16 lists is yours to decide.

## 1. Intent

The user wants "the touch paradigm of Windows 8/8.1, but with the apps of Windows 11" [U]. That means Windows 8's way of working (edge swipes, full-screen apps, a tile Start screen, charms, left-swipe app switching) applied to today's desktop and Store apps. It does not bring back Windows 8's own apps.

- Main device: the user's Lenovo Snapdragon 2-in-1, Windows 11 on ARM64 [U]. It is used both as a laptop (keyboard, touchpad) and as a tablet.
- It "has to be robust" [U].
- Release: public, unsigned, on GitHub Releases [U].

Why build it: Windhawk mods by babamohammed2022 (Oct–Nov 2026) already recreate the Windows 8.1 Start screen and charms bar, but only for mouse and keyboard (touch request: ramensoftware/windhawk-mods#7699). Smooth touch is the user's core goal, and it is exactly what is missing.

## 2. What success looks like

- The user lives in the mode daily on the 2-in-1. Start, charms, switching and snapping all work by touch and feel like Windows 8.1.
- Start and charms motion match Windows 8.1: "Animation must be right, including the charms animations too" [U].
- Robust means [P]:
  - It keeps working through Windows updates, Explorer restarts, sleep, screen rotation, keyboard attach/detach, monitor plug/unplug, and admin apps.
  - It restarts itself after a crash.
  - It never traps the user behind a frozen overlay. The Win key and Ctrl+Alt+Del always get out.

## 3. Goals (v1)

1. **Mode:** always on, in laptop and tablet use alike [U]. A menu exits to stock Windows 11 [U].
2. **Taskbar:** auto-hidden while the mode is on [U].
3. **Charms:** Search, Notifications, Start, Keyboard, Settings [U, 2026-12-27]. No Share or Devices, because Windows 11 apps don't support them [U].
4. **Start screen** that also lists all apps [U], with Windows 8.1 behaviour [P].
5. **Left-edge switcher:** swipe in to pull in the last app; swipe in and back out for the app list [U].
6. **Forced maximize**, with Windows 11 snap allowed [U].
7. **Top-edge drag to a side** to snap an app [U].
8. **Sign-in lands on Start** [U].
9. **Windows 8.1 motion** for Start and charms [U].
10. **Mouse and keyboard equivalents** for all of it: hot corners and shortcuts [P].

## 4. Non-goals

Not in v1, but the design leaves a seam [U]:

- **Live-tile plugins:** tiles with content of their own, such as weather. The layout file leaves room for them. Tiles that show their apps' notifications are in v1 (9.5) [U, 2026-12-27].
- **Own Windows 8.1-style panes** for Search, Wi-Fi, notifications and input language. v1 opens Windows' own panels. Each charm and quick-button action is defined in one place, so an own pane can replace it later.

Out, by the user's decision [U]:

- Changing touchpad gestures or three-finger touchscreen gestures. They keep their Windows 11 meaning in the mode.

- Drag from the top edge down to close an app.
- Windows 8's volume and brightness indicator.
- Windows 8-style notifications.
- A Windows 8.1-style Start button on the taskbar.
- Start background patterns.
- Share and Devices charms.

Not in v1 [C]:

- Screen-reader (UI Automation) support for our custom-drawn UI. Keyboard navigation is in.
- Auto-update. About shows the version and links to the releases page.
- Languages other than English.
- Windows 10.

## 5. Anti-goals: failure even if it works

- Crashing or hanging Explorer (taskbar, desktop).
- Leaving Windows changed after exit, a crash loop, or removal: taskbar stuck on auto-hide, edge swipes stuck off.
- A full-screen overlay of ours that stays up when our app hangs.
- Launching apps as administrator. Start must run unelevated [P]. One exception: "Run as administrator" in an app's menu in All Apps [U, 2026-12-23] and in a tile's menu [U, 2026-12-24], where Windows asks first.
- Taking mouse, touchpad or pen clicks at screen edges: scrollbars at the right edge, browser tabs at the top, the close button in the top-right corner [C].
- Motion that is "close enough" but visibly off from Windows 8.1 [U].
- Shipping Microsoft's Windows 8 files: artwork, icons, sounds [P].
- Going online: no telemetry, nothing downloaded [C].
- Hooks that depend on Explorer's internal struct offsets [C].

## 6. Constraints

- **Windows versions:** Windows 11 24H2 and newer, ARM64 and x64, with or without a touchscreen [P]. The 2-in-1 is the main test device.
- **Development happens on the 2-in-1 itself** [U]. Claude Code runs there, builds natively for ARM64 and runs the tests; the user does the gestures. The code lives in a public GitHub repo [U].
- **Unsigned** [U]. Consequences:
  - No `uiAccess`. Our windows can't sit above Windows' own system UI (Start menu, Search, Quick Settings, Notification Center), and `RegisterPointerInputTarget` is unavailable.
  - UIPI: an unelevated process can't move, maximize, or send input to elevated windows.
  - Smart App Control blocks unsigned EXEs and has no per-app exception, so it must be off. SmartScreen warns on first run. The README explains both [P].
- **Windhawk** (v1.6 or newer, for ARM64) is only needed for the Windows 8.1 look of Windows Search [U, 2026-12-24]. The redirect of the Start button and the Win key, for which it was required at first [U, approach 1], isn't built (section 8).
- **Emulated apps:** many apps on Snapdragon run emulated as x64. Nothing is injected into apps; the only code inside another process is the Search look mod, in SearchHost [P].
- **Copyright:** we redraw everything. Fonts that ship with Windows (Segoe UI, Segoe UI Symbol, Segoe Fluent Icons) are fine to use [P]. WinJS (MIT) gets credit in About for the motion values [C].

## 7. Approaches

1. **Own app plus a small Windhawk mod. Picked [U].** The app does all UI, gestures and window rules. A small mod inside explorer.exe only hands the Start button and Win key to our Start.
   - For: a normal multi-file project with a debugger and tests, so motion is quick to tune. If the app crashes, the taskbar and desktop keep working. A small mod breaks less often on Windows updates.
   - Against: users install both Windhawk and our app. The app is unsigned, so Smart App Control must be off.
2. **Windhawk mods only**, the way the existing Windows 8 mods are built.
   - For: one place to install from. No unsigned EXE, since Windhawk compiles mods on the user's PC.
   - Against: one huge C++ file per mod. A bug crashes Explorer, taking the taskbar and desktop with it. Debugging and motion tuning are slow.
3. **Own app only, no Windhawk.**
   - For: a single download.
   - Against: tapping the taskbar's Start button briefly shows Windows 11's Start before ours replaces it. There is no clean way to intercept it from outside Explorer.

Why 1: the user wants robust and exact motion. Approach 1 keeps our crashes away from Explorer and gives the fastest tuning loop. The mod is the only clean way to own the Start button.

## 8. Architecture

Four parts:

| Part | Runs as | Does |
| --- | --- | --- |
| **metro11 app** | normal user; native ARM64 or x64; one instance | All UI, gestures, hot corners, shortcuts, forced maximize, mode on/off, settings, tray icon |
| **Start redirect mod** (Windhawk); not built, see below | inside explorer.exe | Hands the Start button and Win key to our Start; nothing else |
| **Search look mod** (Windhawk) | inside SearchHost.exe | Windows Search looks like Windows 8.1's Search pane; nothing else |
| **Admin helper** (optional) | elevated; started at sign-in by a scheduled task | Maximizes elevated windows by the same rules; nothing else |

**App and mod** [C]:

- **The Start redirect mod isn't built** [U, 2026-12-27]: metro11's own keyboard hook takes the Win key (9.3), and with the taskbar hidden (9.2) there is no Start button to hand over. What follows about that mod is kept in case it is wanted one day.
- When Windows 11's Start is about to open, the mod checks that the mode is on and the app is alive. If so, it grants the app foreground rights (`AllowSetForegroundWindow`), posts it a "toggle Start" message, and suppresses Windows' Start. Otherwise it does nothing, and Windows' Start opens.
- The mod never blocks Explorer waiting for the app. If the app doesn't confirm within a short timeout (about 300 ms; tune it), Windows' Start opens instead. A hung app never leaves the Win key dead.
- Symbol hooks only. Candidates from prior art, in twinui.pcshell.dll: `XamlLauncher::ShowStartView`, `OnStartButtonPressed`, `OnHotkeyInvoke`, `Dismiss`, `HideStartAndCortana`. The Win8.1 Start Screen mod and swipe-for-10start hook these.
- If a hook can't be resolved on some Windows build, the mod stays inactive and About shows "mod inactive".
- **Search look mod** [U, 2026-12-24], `src/mod/search-look.wh.cpp`: a full-height pane at the right edge that slides in from there, with Windows' own search and results. It is on only while the mode is on, in the colours of Start and the size of the charms.
  - The app writes these into a small file in Search's own temporary folder, the only one that both can use, and removes it as the mode ends.
  - Before anything is typed it lists what was used last, as Windows' own does [U]; Windows 8.1 showed nothing there.
  - No "Everywhere" and no scrollbar [U]. The magnifier opens the selected result, as Enter does [C]. Up and Down skip what the look hides [U].
  - If Search doesn't have the parts the mod knows, as in the new design that Microsoft is rolling out, or in high contrast, Search stays as Windows made it. The title is English only [C].
  - A finger held on a result opens its menu as it lifts; only a mouse or pen drags a result [C]. Without that, a held finger starts a drag that never ends, and Search hangs.
  - The same window draws the search box of Windows' own Start menu, so the look goes on as Search opens and off as it closes.
- Without Windhawk the app still runs, and Search looks as Windows made it. The taskbar's Start button opens Windows 11's Start; the option in 9.2 hides it with the taskbar.

**Admin helper** [P helper; C details]:

- Optional. Offered on first run and in About. Installing it costs one UAC prompt. During that prompt it copies itself into `%ProgramFiles%\metro11` and creates a scheduled task that runs it from there at sign-in, with highest privileges.
- It never runs from the unzipped folder. Any program can write there, and would get administrator rights at the next sign-in.
- It is passive and takes no commands. It only watches elevated top-level windows and applies the forced-maximize rules while the mode is on. It never launches anything.
- So Windows may block snapping or closing an elevated window by gesture. When that happens, the card springs back and a one-time hint explains why.
- Anything it reads from user-writable places is untrusted. Keep that parsing trivial.

**Crash and hang recovery** [P restart; C details]:

- A watchdog restarts the app after a crash, or when its UI thread hangs.
- After 3 crashes within 5 minutes, the watchdog restores stock Windows settings, turns the mode off so the next start begins with only the tray icon [U], stops, and shows a notice. This bounds the damage of a crash loop.

**Settings we change, and restore** [C]:

- Before changing a Windows setting (taskbar auto-hide; left- and right-edge swipes; Snap Assist), record its original value. Exiting the mode restores it.
- About has "Uninstall": it exits the mode, restores settings, and removes autostart. If the admin helper is installed, it also removes the helper's task and its `%ProgramFiles%\metro11` folder, which costs one UAC prompt. Then the user deletes the unzipped folder. The README also lists the manual restore steps.

**Packaging** [C]:

- One zip per architecture (ARM64, x64) on GitHub Releases. No installer. Unzip and run `metro11.exe`.
- First run registers autostart (HKCU Run key), offers the admin helper, and shows how to add the mod.
- The mod ships as a `.wh.cpp` file in the repo and in each release. In v1 the user adds it in Windhawk's editor (new mod, paste, compile). Submitting it to the Windhawk catalog can come later.
- Settings and the Start layout are JSON files in `%LOCALAPPDATA%\metro11`.

## 9. Behaviour

### 9.1 The mode

- **Entering** [U/P]:
  - Taskbar auto-hide on.
  - Windows' left- and right-edge swipes off.
  - Snap Assist off, Windows' offer of apps for the other half after a snap [U, 2026-12-28]: the value `SnapAssist` under `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced`, no value meaning on.
  - The Win key goes to our Start.
  - Forced maximize, charms, switcher, hot corners and shortcuts on.
- If metro11 can't save Windows' own settings, the mode doesn't start: nothing of it runs, a notice says so, and the tray offers "Enter Windows 8 mode" again [U, 2026-12-19].
- **Exiting**, from Settings charm > "Exit Windows 8 mode" [P]:
  - Everything above goes back to stock Windows 11.
  - Open windows stay maximized; they don't return to their old sizes.
  - The app stays in the tray. Tray menu > "Enter Windows 8 mode" re-enters.
- The mode state survives sign-out and restart [C]. If the user exited, the next sign-in stays stock with only the tray icon.
- Sign-out and shutdown leave the mode's settings in place; the next sign-in finds them already applied [U].
- Tray menu [C]: Enter or Exit Windows 8 mode, the right edge's width [U], the charms' size [U], Start's size [U, 2026-12-19], the switcher's size [U, 2026-12-26], "Hide the taskbar" [U, 2026-12-27] "Battery % and network speed" [U, 2026-12-30] and "Clear notifications when opening a tile" [U, 2027-01-01], export and import of the Start layout [U, 2026-12-23], and Quit. Quit exits the mode first. It means "stop for now": the next start enters the mode again if it was on [U].

### 9.2 Taskbar

- Use Windows' own auto-hide (`SHAppBarMessage` with `ABM_SETSTATE`) [U]. Swiping up from the bottom, or moving the mouse to the bottom edge, shows it. That is Windows' own behaviour [U].
- We never touch the bottom edge. Don't use the `AllowEdgeSwipe` policy: it turns off all edges, probably including the bottom swipe [P].
- **Option "Hide the taskbar"** [U, 2026-12-27], in the tray menu and in the Settings charm, off at first: the taskbar is gone completely, on all displays, also when the mouse goes to the bottom edge. metro11 does what it is needed for: running apps at the left edge (9.6), the programs' icons beside the clock box (9.4), the touch keyboard and notifications as charms (9.4), the Win key (9.3).
  - It comes back when the option is switched off, the mode ends, metro11 quits, or keeps crashing.
  - A swipe up from the bottom edge still opens Windows 11's Start; that is Windows' own, and accepted [U].
  - Not replaced [U]: unread numbers and progress bars on app buttons, the buttons' right-click menus, dragging a file onto a button, the mark for new notifications.
  - An app that wants attention (its button would blink) shows a sign at the left edge, where the strip comes from [U]: its icon, for 5 seconds in which the PC is in use; a tap opens the app [C]. None for an app that is in sight already, snapped beside the one in front: there only the mark in the list (9.6) [U, 2026-12-27]. After the user has sent an app's sign away, that app gets no new one until it has been in front [U, 2026-12-27]. None over a full-screen program [C].
- Without that option, Windows shows the taskbar over Start while Windows Search is open. It lifts the taskbar to a level (window band 6) that a normal program's window can't lie above; measured on 2026-12-24. The option above is the way around it [C].

### 9.3 Input

**Touch edges:**

- Right edge: charms. Left edge: switcher. Top edge: snap gesture [U/P].
- Edge swipes are touch only. Pen and mouse use the corners [C].
- Mechanism [P; changed by the prototype, see `docs/prototypes/edge-spike-findings.md`]:
  - Turn off Windows' own left- and right-edge swipes the way Settings > Bluetooth & devices > Touch does [U]:
    - The undocumented `SystemParametersInfo` actions 0x92 (get) and 0x93 (set) work on a 17-DWORD touch-settings struct; the left edge is index 14, the right edge index 15.
    - The registry values `Left_Edgy_Enabled` and `Right_Edgy_Enabled` under `HKCU\Software\Microsoft\Wisp\Touch` are only win32k's saved copy. Writing them changes nothing until the next sign-in.
    - Guard against a different struct layout on other Windows builds: check the values win32k saves. If the check fails, leave Windows' swipes alone and tell the user [C].
  - Thin topmost windows of ours along the left and right edges catch touches that start there, so the app underneath doesn't react too. Both have the same width [U, 2026-12-28], 4 DIP by default (the right one was narrowed from 6 on the device, 2026-12-12; the left one was 8 until 2026-12-28); the option "Side edge width" sets it, 2-8 DIP [U].
  - On the left and right, the finger position comes from pointer messages.
  - The top edge comes from the digitizer's Raw Input (`RIDEV_INPUTSINK`, HID usage page 0x0D) [U]. Windows swallows quick swipes from the top bezel before any window sees them, so a strip can't catch them, and no app reacts to them either.
  - Slower drags from the top do reach the app and would move its window as well. So a strip lies along the top too, 12 DIP, as wide as the zone in which a swipe from the top may begin: it takes touches there and does nothing with them [U, 2026-12-25]. A tap in the topmost 12 DIP therefore does nothing; mouse, touchpad and pen reach the app.
- **Mouse pass-through** [C]: an edge strip must never take a mouse, touchpad or pen click. One known approach: the strip turns click-through as soon as the mouse enters it, and comes back when the mouse leaves the edge or touch is used (any Raw Input contact). The prototype proved this. The touch that brings a strip back still goes to the app underneath; the next one is ours.
- **Edge taps** [U]: a tap in the outermost few pixels goes to us, not to the app. That is accepted. Strips are as thin as the touchscreen allows; see the widths above.
- **Scrollbars stay reachable** [U]: a strip stays well under a scrollbar's width. Scrollbars at the right edge of a maximized app can still be dragged by touch, and fully by mouse, touchpad and pen. Exception found on the device [U, 2026-12-12]: Windows 11's thin scrollbars that hug the edge (Notepad's, for one) sit under the strip at any width that still catches swipes, so they can't be dragged by touch while the mode is on; touchpad, mouse and pen still work, and a finger can pan the content.
- Edge strips exist only on touch displays [C].
- Edges stay active over full-screen apps, as in Windows 8 [C].

**Mouse: hot corners** [P]:

- Top-left: previous app. Slide down the left edge: the switcher list.
- Bottom-left: Start.
- Top-right or bottom-right: charms hint; the bar turns solid, with the charms' names, when the mouse slides along the edge or points at a charm [U, 2026-12-27].
- A corner reaches 24 DIP along the side edge; the option "Corner size" sets it, 12-48 DIP [U, 2026-12-28; the numbers C]. Only the outermost column of pixels counts, so a click beside it reaches the app.
- As in Windows 8.1, a corner shows a small tip of ours, and the user clicks the tip. Until the tip shows, a corner never blocks a click on the app beneath [C]. The bottom-left tip is a square as tall as the taskbar, and a shine runs over its logo about half a second after it appears [U, 2026-12-23].
- A corner stays quiet while a mouse or touchpad button is held: dragging a window, a scrollbar or a file into it shows nothing, nor does letting go there [U, 2026-12-19]. A hint that shows already goes as a button goes down beside it [C].

**Keyboard** [P]:

- Win: Start. Win again: back to the last app. By metro11's own keyboard hook [U, 2026-12-27]: a lone press, let go within half a second; held longer it stays Windows' own [C]. The touch keyboard's Windows key stays Windows' own too.
- Win+C: charms. Win+I: Settings charm. Win+Q: Search. Win+Tab stays Windows' own Task View [U, 2026-12-25].
- These replace Windows 11's meanings only while the mode is on.
- Known limit [C]: while an elevated app has focus, an unelevated app can't see these keys. There the Win key opens Windows 11's Start.

### 9.4 Charms [P unless tagged]

- **Open:** right-edge swipe, right corners, or Win+C.
- **Bar:** solid black, full height, at the right edge. Five charms, with Start in the middle: Search, Notifications, Start, Keyboard, Settings [U, 2026-12-27].
- **Clock box:** shows bottom-left while the bar is open: time, day and date, network and battery. Without a connection the network's symbol has an X, without internet a "!" [C]. Option "Battery % and network speed", off at first [C]: small numbers below the two symbols, the battery's percentage [U, 2026-12-27] and the network's speed, down and up together, in Mbps [U, 2026-12-30]. The speed is there as the box opens: it is measured in the background too [U, 2026-12-30], every 5 seconds, and every second while the box is up; "0.3 Mbps", "48 Mbps", "1.2 Gbps" [C]. On the charger the battery has a bolt [U, 2026-12-27].
- **Program icons** [U, 2026-12-27]: beside the clock box, of the same height, the icons that running programs have in the taskbar, also those hidden there; not metro11's own. A tap is a click, a hold or a right-click opens the program's own menu [C]. After a mouse has left the bar, the clock and the icons stay 2 seconds longer [C].
- **Notifications charm:** Windows' Notification Center.
- **Start charm:** opens Start, or returns to the app if Start is already open. Held, it opens Windows' Click to Do, where Windows has it [U, 2026-12-27].
- **Keyboard charm:** shows or hides Windows' touch keyboard, over the app or Start [U, 2026-12-27].
- **Search charm:** opens Windows Search (Win+S) [U].
- **Settings charm:** opens our pane, in Start's background colour from Personalize [U, 2026-12-27]. Title "Settings", subtitle "Windows 8 mode".
  - Items: Personalize (Start colours and background): a background colour and an accent colour from Windows 8.1's palette, and "Show my desktop background on Start" [U, 2026-12-19]; Options, with what the tray menu has: the sizes of the charms, Start and the switcher, the right edge's width, export and import of the Start layout, Quit [U, 2026-12-26], "Hide the taskbar" [U, 2026-12-27], "Battery % and network speed" [U, 2026-12-30], "Clear notifications when opening a tile" [U, 2027-01-01]; Exit Windows 8 mode; About.
  - Options scrolls below its title where the screen is too low for all of it [U, 2027-01-01]: by finger, wheel and touchpad, and along with the keyboard. The other pages are drawn smaller there.
  - Six quick buttons, each with its current value under the icon, kept up to date while the pane is open, without a background until touched, as Windows 8's [U, 2026-12-30]. The pane stays on screen under the Windows panels they open, and closes once the user moves on to anything else [U, 2026-12-13].
    - Wi-Fi (network name): Windows' network list [U/P].
    - Volume (level): Quick Settings [P].
    - Screen (brightness in percent [U, 2026-12-30]; "Screen" without a built-in screen [C]): Quick Settings [P].
    - Second screen: Windows' own list (Win+P) [P]; Notifications was here before it became a charm.
    - Power: our own menu with Sleep, Shut down and Restart [P], and Hibernate where Windows' own menu shows it [U, 2026-12-24]. Shut down and Restart must install pending Windows updates, as Windows' own do (for example `InitiateShutdown` with `SHUTDOWN_INSTALL_UPDATES`) [C]. On a PC with only Modern Standby, Sleep turns the display off, which enters standby and locks the PC as Windows' own Sleep does [C; tried on the 2-in-1, 2026-12-11].
    - Keyboard (input language): Windows' input switcher, through Win+Space [U]. It switches to the next keyboard at once; Windows 11 can't show its list without switching.
  - "Change PC settings": opens the Settings app [P].
- **Close a pane or the bar:** tap outside it, swipe it back to the right, or press Esc. The tap outside also reaches what it lands on [U]: the bar and panes are windows only as big as they look, so a hung app never leaves a screen-wide layer behind.
- Every charm and quick-button action goes through one dispatch point, so own panes can replace Windows' panels later [U].

### 9.5 Start screen [P unless tagged]

- **Open:** Win key, Start charm, or bottom-left corner.
- **Layout:** full screen, over the taskbar. Header "Start". Tiles in named groups scroll sideways with momentum (touch, mouse wheel, touchpad).
- **Top right:** as in Windows 8.1 Update:
  - User name and picture, with a menu: Lock, Sign out.
  - Power: Sleep, Hibernate (as in the Power charm) [U, 2026-12-24], Shut down, Restart.
  - Search: opens Windows Search, over Start, which stays open as with the Search charm [U, 2026-12-27].
- **Tiles:** small, medium, wide and large, with the app's icon and name.
  - **Notifications** [U, 2026-12-27]: a medium, wide or large tile shows its app's notifications, those in Windows' Notification Center, in turn with its icon: all of them, 6 seconds each, a large tile three at a time. Every tile with notifications has their number at the bottom right; a small one shows only that. A tap still opens the app. Edge sends the notifications of the web apps it installed (Gmail, say): they are on the web app's own tile, not Edge's [U, 2026-12-30], also if that tile isn't on Start [C]. Those of websites in a tab are on Edge's tile.
  - They are read from Windows' own database, read-only, and only while Start is open; Windows' privacy setting for notifications counts. Their texts are never logged or stored. If the database can't be read, tiles show icon and name [C].
  - Store apps: background colour from the package manifest; the picture is the app's icon, not the package's own tile images [C, plan 4a].
  - Desktop apps, and Store apps with a transparent background: a colour picked from the icon, as Windows 8.1 did.
- **Tap a tile:** switch to the app's most recent window if one is open, as Windows 8.1 did; otherwise launch the app. Its window is always maximized then, also if it was snapped or of any other size [U, 2026-12-27]; the same from All Apps and from Windows Search over Start [C]. Excluded, fixed-size and administrators' windows stay as they are [C]. Each tile has its own switch, "Always open a new window", in its menu; it is off for every tile at first [U, 2026-12-23]. With the option "Clear notifications when opening a tile", off at first [C], that also dismisses all of its app's notifications, in Windows' own list too [U, 2027-01-01]; not with its live tile off, nor when the app is opened some other way.
- **Desktop tile:** shows the desktop, like Win+D.
- **Customize:** press-and-hold or right-click a tile opens a small white menu at the tile, for touch and mouse alike: its size, "Always open a new window", the same items for its app as in All Apps (Uninstall, and for desktop apps Open file location and Run as administrator) [U, 2026-12-24], Unpin from Start [U, 2026-12-23]. Above them its app's notifications, in a part that scrolls: a tap opens one, an X dismisses it; "Clear notifications" dismisses all of that app's, in Windows' own list too; "Turn live tile off" [U, 2026-12-27]. The first command, below the notifications, is "Open new window", once, whatever is open; a tile that always opens one doesn't have it [U, 2027-01-01]. A notification that doesn't say what it opens opens its app [C]. A tap outside an open menu on Start only closes the menu; it starts nothing [U, 2026-12-23]. Hold and drag (the mouse: just drag) moves it; the other tiles make room. Dropping a tile between two groups makes a new group. Groups can be named, by a menu on the group.
- **Pinch:** zoomed-out view of all groups (semantic zoom); also Ctrl + mouse wheel and a "-" button at the bottom right. Tap a group to go to it, drag one to move it [U, 2026-12-23].
- **Background:** the Windows 8.1 colour palette, purple by default (Windows 8.1's scheme 18: #180052 with accent #4617B4 [U, 2026-12-19]), with an option to use the desktop wallpaper. Set in Personalize.
- **First run:** pins whichever of these exist: Edge, File Explorer, Settings, Store, Photos, Outlook, Calendar, Terminal, Desktop.
- **Layout file:** saved automatically; it can be exported and imported. It has a version number and room per tile for a future live-tile plugin [U seam; C format], and `"liveOff"` for a tile that shows no notifications.
- **Typing on Start:** opens Windows Search and passes the typed text on [P; C details]. Tried first: 10 of 10 words arrived whole and in order, 2026-12-23. Start stays open under Windows Search, however it was opened [U, 2026-12-24]. What is opened from it comes up behind the flip, as from a tile [U, 2026-12-24]: the app's logo flips out of the place where Search was [C]. A window of no known app comes up without a flip.
- **Opened from Windows Search with Start closed:** the same flip, also for what its menus open (Open file location, Uninstall) [U, 2026-12-26]. As Search opens, metro11 takes a picture of the screen, and shows it over everything from the choice until the flip covers it, so the new window isn't seen before [U]. The picture is only kept in memory, and goes with Search. After 2 s without a window it goes, and the flip still comes if the app does within 10 s [C]. "Run as administrator" gets no flip [U].
- **Keyboard:** arrow keys move between tiles; Enter launches; Esc or Win returns to the last app [C].

**All Apps** [P]:

- Swipe up on Start, or tap the down arrow. Swipe down, or tap the up arrow, to return.
- Lists every app in Windows' Apps folder: the same list Windows 11's Start shows, desktop and Store apps.
- A–Z columns, sorted by name or by install date ("by name ⌄"). Pinch for an A–Z jump list.
- Press-and-hold or right-click an app for its menu: Open new window [U, 2027-01-01], Pin to Start or Unpin from Start, Uninstall, and for desktop apps Open file location and Run as administrator. Open file location and Uninstall flip like an app that starts, so that File Explorer or Settings isn't seen opening [U, 2026-12-24]. Newly installed apps are marked "NEW", and Start says how many there are at the bottom left [U, 2026-12-23].
- The search box opens Windows Search [C, follows the user's decision on Search].
- Tapping an app behaves like tapping its tile [C].

### 9.6 Switcher [P]

- **Swipe in from the left edge:** the previous window (second in most-recent order) follows the finger as a live thumbnail card.
  - Let go past a threshold: switch to it. It is always maximized then, whatever it was before [U, 2026-12-26].
  - Pause first, and then drop it at the left or right side: it snaps there. With two apps side by side it takes that one's place [U, 2026-12-26]; with one maximized, that one makes room (9.7).
  - A quick flick switches straight away.
  - Drag back to the edge: the switcher list opens. On the way back it slides in with the finger, the nearer the more, and out again if the finger turns [U, 2026-12-26].
  - Swipes soon after each other go further back through the windows, as in Windows 8. After a few seconds in one window, the next swipe brings the one before it again [U, 2026-12-24].
  - With two apps snapped side by side, it skips the one that is in sight already and brings the last one that isn't; so does the top-left corner. The list still has it [U, 2026-12-24].
  - If no other window is open, the swipe does nothing.
- **List:** a black strip down the left side. One entry per window, like Alt+Tab, most recent first, with live thumbnails. The window in front isn't in it [U, 2026-12-24]. Start sits at the bottom: the same square, in the same place, as the bottom-left corner's tip [U, 2026-12-26].
  - All entries are the same size, whatever the window's: its picture fills the width, its top always shows, and what is too high is cut off at the bottom, as in Windows 8 [U, 2026-12-26].
  - Its measures are Windows 8's, taken from screenshots: pictures 94 DIP high in the screen's landscape proportions, 10 DIP apart, the name on a dark band over the picture's bottom [U, 2026-12-26: "just keep faithful to Windows 8/8.1"].
  - It has a size of its own, 100%, 120% or 140%, in the tray menu and in the Settings charm [U, 2026-12-26].
  - An app that wants attention is marked [U, 2026-12-27]: its name's band has the accent colour, until the app has been in front [C].
  - When the windows don't fit the screen's height, the list scrolls vertically with momentum, by touch, mouse wheel and touchpad [U, 2026-12-19]. Start stays fixed at the bottom of the screen while the windows above it scroll [U, 2026-12-19].
- **In the list:**
  - Tap a thumbnail to switch to it.
  - Drag a thumbnail out [U, 2026-12-24]: dropped in the middle, its window opens full screen; at the right side or just beside the list, it snaps there; back on the list, or with Esc, nothing changes. The list stays while dragging, and an outline shows where the window would go; over the list there is none.
  - Press-and-hold: Snap left, Snap right, Close.
- **Mouse:** top-left corner, then slide down the edge. **Keyboard:** none; Win+Tab stays Windows' own [U, 2026-12-25].
- Windows from all monitors appear in one list [C]. One that is chosen, also by the swipe, the corner or a drop at a side, comes to the monitor where that was done [U, 2026-12-28]. A full-screen video or game stays where it is [C].

### 9.7 Top-edge snap [U yes; P mechanics]

- Drag down from the top edge: the current app shrinks to a card under the finger, as in Windows 8. With two apps side by side it is the one under the finger, also if the other is in use [U, 2026-12-24].
- Drop it at the left or right side: it snaps there.
- Drop it anywhere else: it goes back to maximized. It never closes the app [U].
- Let go less than 120 DIP from the edge: the window goes back as it was, also a snapped one [C].
- The mouse does the same with a window's title bar [U, 2026-12-28; the mechanics C]. Clicks and drags at the top edge still belong to the app: only when Windows begins to move a maximized or snapped window, because the app said that its title bar is there, that move ends and the card follows the mouse. So a browser's tab can be dragged as ever, and a window without a title bar can't be dragged. It counts from where the drag began, in any direction, also onto another monitor. Esc ends it.

All snapping, here and in the switcher, is Windows 11's own snap, so Windows and forced maximize both treat the result as snapped [P]. Windows has no public snap API. Sending Win+Left or Win+Right to the window is the known route [C].

In portrait, windows snap to the top and the bottom half instead of left and right, in every gesture and in the menu [U, 2026-12-26]. The keys are Win+Alt+Up and, for the bottom, Win+Alt+Down right after it: Win+Alt+Down alone only restores a maximized window (tried on the device).

**A maximized app makes room** [U, 2026-12-28], as in Windows 8.1: an app that is dropped on a half, by whichever gesture or by its menu, sends the maximized app that shows there to the other half. With an app from the left edge or out of the list that is the one in front; with the app in front itself, dragged from the top edge or by its title bar, the one right behind it. The dropped one is in front afterwards. In portrait the same with top and bottom. Two apps side by side stay as they are but for the one whose place is taken. If the maximized app can't be snapped (a fixed size, a dialog open, an administrator's, excluded), or Start is open over it, only the dropped one snaps, and nobody is told; if the dropped one is an administrator's, nothing moves. The maximized app goes first, so that the other one ends up in front [C].

Where no app makes room, a gesture makes one snap, and the other half shows what is behind it: Snap Assist is off in the mode (9.1). On the user's PC it never came after a snap by keys anyway, with the value 0, 1 or none (tried 2026-12-28).

### 9.8 Forced maximize [U/P]

- Only resizable main windows get maximized: top-level, visible, unowned, not a tool window, resizable with a maximize box, not cloaked, not ours, not shell UI. Dialogs, fixed-size windows and popups are left alone [P]. The exception is the shell's own Open/Save file pickers and folder pickers: they are maximized too, for room to work by touch, as Windows 8's pickers were full screen [U].
- Title bars stay [P].
- Minimize is allowed. A restored window comes back maximized [P].
- Windows snapped by Windows 11 (halves, thirds, quarters, snap layouts) are left alone [U], until the app is opened from Start (9.5).
- Apply the rule when a window appears, when it is restored, and when a move or resize ends without a snap.
- Work from outside the apps, through window events [P]. Elevated windows only with the admin helper [P].
- A window that is maximized, but was then made smaller by its app, is maximized again, after a second [U, 2026-12-24].
- Never fight an app: give up on a window after a few failed attempts [C]. A move by the user is no such attempt.
- The settings file holds an exclusion list of apps. No UI for it in v1 [C].
- Maximize on the monitor the window is on [C].

### 9.9 Sign-in

- The app starts at sign-in. In the mode, it opens Start once the desktop is ready [U/P].

## 10. Look and motion

**Look** [U: Windows 8.1, faithful]: flat solid colours, square corners, Segoe UI (Light for large text), a solid black charms bar and a black clock box (88% opaque, as in the mockup the user chose), and the Windows 8.1 Start palette. The charms, clock box, Settings pane and menus can be drawn larger than Windows' scale, 100%, 120% or 140%, from the tray menu [U, 2026-12-13]; Start has its own size, 100%, 120% or 140% [U, 2026-12-19], or 80% [U, 2026-12-27]: with Windows at 125%, that is Windows 8.1's basic size, 150 pixels for a medium tile.

Mockups the user saw are in `docs/superpowers/specs/2026-12-05-metro11-mockups/`. They are HTML fragments from the brainstorm viewer.

- `visual-style.html`: the user chose option A.
- `charms.html` predates two decisions. The Search pane it shows is a later option; v1 opens Windows Search. Volume and Screen now open Quick Settings instead of our own sliders.
- Icons and colours on the tiles are placeholders; real ones come from the installed apps.

**Motion** [U: essential]:

- Start from the values in Microsoft's WinJS `Animations.js` (MIT) [P]:

| Animation | Values |
| --- | --- |
| Main easing curve | `cubic-bezier(0.1, 0.9, 0.2, 1)` |
| Panels in and out (charms panes) | translate 364 px, 550 ms |
| Edge UI in and out | translate 70 px, 367 ms |
| Popups in (menus) | opacity 83 ms; translate 50 px, 367 ms |
| Press down and up (tiles, buttons) | scale 0.975, 167 ms |
| Content enter | translate 28 px, 550 ms; opacity 170 ms |
| Page enter | items staggered 0, 83, 166 … ms, capped at 333 ms; 1000 ms each |
| Fade in, fade out, cross-fade | 250 ms, 167 ms, 167 ms |

- Caveat [C]: WinJS on GitHub is version 4, which retuned some animations for Windows 10. Where Windows 8.1 differs, Windows 8.1 wins.
- Then match Windows 8.1 frame by frame against references [P]: Start open and close, tile press and tilt, app launch zoom, All Apps transition, zoom-out, charms bar and clock box in and out, panes, switcher.
- References [U]:
  - The user has a Windows 8.1 ISO. A Windows 8.1 virtual machine on an x64 PC records motion triggered by mouse or keyboard. The 2-in-1 can't run 8.1, because 8.1 has no ARM64 version.
  - Finger-driven motion (switcher card, top-edge drag, charms swipe) comes from existing online videos.
  - The user's eye, on the 2-in-1, is the final judge.
- Starting an app: its tile flips over and grows into a full-screen splash in its colour with its icon, which stays until the app's window is there and maximized. Switching to an open window flips the same way, to a picture of that window as it is, or of the maximized one if it was snapped or minimized [C]; where a picture is difficult, a minimized or protected window say, to the icon. Pictures stay in memory and go with the splash [U, 2026-12-23].
- A tile's next notification: the tile's content moves up by its height, 2000 ms on the main curve (WinJS's `createPeekAnimation`); each tile at a moment of its own [U, 2026-12-27: the mockup].
- Animations run on the system compositor, so they stay smooth when our UI thread is busy [P]. Except live pictures of windows: the compositor can't move those, so metro11 does, once per frame (measured 2026-12-24).
- Targets [C]:
  - No dropped frames at the display's refresh rate on the 2-in-1.
  - Start starts animating within 100 ms of the Win key or tap.
  - Anything that follows a finger is at most one frame behind the latest touch position.

## 11. Robustness: required behaviour

| Event | Required behaviour |
| --- | --- |
| App crash | The watchdog restarts the app; the mode carries on. Crash loop: restore stock settings, show the taskbar, stop, notify [C]. |
| App hang | The Win key falls back to Windows' Start. Other programs' icons never wait for the hung app. The watchdog restarts the hung app [C]: within about 3 s while a full-screen window of ours (Start) is up, about 20 s otherwise [U, 2026-12-19]. |
| Explorer restart | The app re-adds its tray icon and re-applies taskbar auto-hide if it was lost, hides the taskbar again if that is chosen, and receives the programs' icons again. metro11 never keeps Explorer from starting. |
| A Windows update breaks a mod hook | The mod stays inactive, Windows' Start works, and About shows "mod inactive" [C]. |
| Sleep, lock, resume | Everything works after resume. No stale overlays. |
| Rotation, scale or resolution change | Re-layout. Edge strips move with the screen edges. |
| Keyboard attach or detach | Nothing changes; the mode is always on [U]. |
| Monitor plug or unplug | Corners and strips follow the monitors. |
| Elevated apps | Maximized only with the helper; otherwise left alone. Our app never crashes or hangs over them. |
| UAC prompt, Ctrl+Alt+Del, lock screen | Our UI doesn't show there, and carries on afterwards. |

## 12. Platform details [C]

- No touchscreen: everything works by mouse and keyboard, and there are no edge strips.
- Several monitors:
  - Start, charms and switcher open on the monitor where they were invoked: the corner's or edge's monitor, or for shortcuts, the foreground window's monitor.
  - An app opened from Start comes to Start's monitor, also if it was open on another one [U, 2026-12-28]. Each of its windows is moved once: an app that goes back may [C]. A full-screen video or game and an administrator's window stay where they are [C].
  - So do Windows' Search, Notification Center, Quick Settings and Wi-Fi list when metro11 opens them [U for the first two, 2026-12-28]. Windows opens them on the main monitor only, so metro11 moves them as they come, and back as they have closed. Opened by Windows' own keys they stay on the main monitor [C]. On a monitor less tall than the main one, Notification Center's lowest row (the focus timer) is cut off: Windows doesn't lay it out again for the new height.
  - Hot corners work on every monitor, also where another one lies beyond the edge [U, 2026-12-28]: the cursor stops there, in all of the corner's size. Windows does so only in its outermost 6 px; a low-level mouse hook does the rest, and only while there are several monitors. A drag, a touch, a pen and a program's own moves pass [C]. Sliding on from such a corner, up or down the side edge, the cursor doesn't slip onto the other monitor [U, 2026-12-28]: the edge holds it until it has gone further in than the strip is wide, or has pushed across by 100 DIP more than it went along [C]. Pens aren't held; for them, up to 24 DIP over that edge still counts as on it while a hint, the bar or the strip is up [C]. Edge strips exist only on touch displays.
- Per-monitor DPI aware (v2). WinJS pixel values are effective pixels at 100% scale.

## 13. Technology

- C++ for the app and the mod [U: accepted Claude's recommendation].
- App [C]: C++20 and C++/WinRT.
  - Windows.UI.Composition for the visual tree and animations, including `InteractionTracker` for finger-driven scrolling with inertia.
  - Direct2D and DirectWrite, drawn into composition surfaces.
  - DWM thumbnails for live window previews.
  - No XAML and no WinUI 3, so there is no runtime to ship [P].
- Build [C]: CMake and MSVC (Visual Studio Build Tools), for ARM64 and x64. GitHub Actions builds the release zips. Installing the toolchain on the 2-in-1 is a plan step.
- Mod: one Windhawk `.wh.cpp` file, compiled by Windhawk on the user's PC.

## 14. Testing and verification [C]

- Unit tests for pure logic: window rules, most-recent order, the layout model and file, gesture recognizers.
- Gesture recognizers are tested by replaying touch traces recorded on the 2-in-1.
- Motion: side-by-side frame comparison with Windows 8.1 recordings.
- On the 2-in-1: a manual checklist covering section 11.
- The x64 build gets a smoke test under x64 emulation on the 2-in-1.

## 15. Risks, and what to build first

1. **Edge capture (highest risk).** Build a throwaway prototype first and run it on the 2-in-1 [P]. It must show:
   - Windows' left and right swipes switch off and back on without signing out.
   - Edge touches reach our strip, and the app beneath doesn't react.
   - Finger tracking is smooth.
   - Mouse, touchpad and pen clicks pass through at the edges.
   - A scrollbar at the right edge of a maximized app can still be dragged by touch and by mouse.
   - All of this works over elevated, full-screen and Store-app windows.

   If it fails, stop and take the options back to the user. One fallback is to keep Windows' own swipe recognizer and redirect its result through the mod, but that loses the finger-following motion.

   Result (2026-12-05): passed for the left and right edges once Windows' swipes were switched through `SystemParametersInfo`. The top edge needs Raw Input. The user decided to go ahead [U]. Details: `docs/prototypes/edge-spike-findings.md`.
2. **Mod hooks drift with Windows updates.** The fail-safe in section 8 covers this. Check after each Windows feature update.
3. **Motion fidelity** depends on good Windows 8.1 references. Get them early.
4. **Smart App Control** must be off. The README says so.
5. **Snap has no API.** The Win+Arrow route may misbehave with some apps, and Windows blocks it for elevated windows (section 8).

## 16. Left to the builder

- Internal structure, file layout, IPC details, and the watchdog mechanism.
- The exact Explorer functions to hook.
- The detailed window filters: the Alt+Tab-like list and the forced-maximize rules.
- How to trigger Windows' snap, open Windows' panels, and pass typed text to Windows Search.
- Tile grid metrics and Windows 8.1 palette values, measured from references.
- Glyphs and icons: Segoe glyphs or our own drawings.
- Settings and layout file formats.

## 17. References

- Prior art: [Charms Bar Recreation PR #6367](https://github.com/ramensoftware/windhawk-mods/pull/6367), [Start Screen PR #6851](https://github.com/ramensoftware/windhawk-mods/pull/6851), [touch issue #7699](https://github.com/ramensoftware/windhawk-mods/issues/7699), [swipe-for-10start](https://github.com/Zhanyuanium/swipe-for-10start).
- Motion: [WinJS Animations.js](https://raw.githubusercontent.com/winjs/winjs/master/src/js/WinJS/Animations.js), [WinJS licence (MIT)](https://raw.githubusercontent.com/winjs/winjs/master/License.txt).
- Edge swipes: [Elevenforum: edge swipe settings](https://www.elevenforum.com/t/enable-or-disable-touch-screen-edge-swipe-gestures-in-windows-11.3717), [AllowEdgeSwipe policy](https://learn.microsoft.com/en-us/windows/client-management/mdm/policy-csp-lockdown).
- Unsigned apps: [Smart App Control FAQ](https://support.microsoft.com/windows/smart-app-control-faq-285ea03d-fa88-4d56-882e-6698afdb7003).
- Windhawk on ARM64: [Windhawk v1.6](https://ramensoftware.com/?p=3214).
