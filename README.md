<h1 align="center">metro11</h1>

<p align="center"><b>What Windows 8.1 should have been, on the Windows 11 you already have.</b></p>

<p align="center">
Tiles on Start. Charms from the right edge. Your last app from the left.<br>
Full screen, finger first, and gone again with one tap.
</p>

<p align="center">
<img alt="Windows 11, 24H2 or newer" src="https://img.shields.io/badge/Windows%2011-24H2%20or%20newer-4617B4">
<img alt="ARM64 and x64" src="https://img.shields.io/badge/ARM64%20%7C%20x64-native-180052">
<img alt="C++20" src="https://img.shields.io/badge/C%2B%2B20-1.5%20MB-555555">
</p>

![Start opens over the mail app, a finger flicks the tiles sideways, a tapped tile flips over and becomes the browser, and a swipe from the left edge brings the mail back](docs/media/start.webp)

Windows 8.1 had the best touch interface Windows ever had. You swiped, and things came along with your finger. Today's 2-in-1s are far better tablets than those of 2013, but on them Windows 11 is a desktop with a little more space between the buttons.

metro11 brings that way of working back: for the apps you use today, on the Windows you have today.

**[Touch](#it-follows-your-finger) · [Motion](#it-moves-like-the-original) · [Live tiles](#the-tiles-are-alive) · [Every day](#made-for-every-day) · [Windows 11](#windows-11-stays-windows-11) · [No taskbar](#no-taskbar-if-you-like) · [Get it](#get-it) · [Limits](#what-it-cant-do)**

---

## It follows your finger

Nothing here is a gesture that sets off an animation. The charms, the app card and the list of apps are attached to your finger: slow down and they slow down, turn back and they turn back, let go and they carry on at the speed you gave them.

![A finger brings the charms in from the right edge, with the clock and the icons of running programs at the bottom left](docs/media/charms.webp)

| Swipe | What comes |
| --- | --- |
| In from the **right** edge | The charms: Search, Notifications, Start, Keyboard, Settings |
| In from the **left** edge | Your last app, as a live picture under your finger. Let go, and you're in it |
| In from the left **and back out** | The strip with all open apps |
| In from the left, **pause, drop at a side** | That app, side by side with this one, which makes room by itself |
| Down from the **top** edge | The app shrinks to a card. Drop it at a side to put it there |
| **Up** on Start | All your apps, by name or by date |
| **Pinch** on Start or All Apps | Everything from above: your groups, or the letters A to Z |

![A finger from the left edge brings the last app in as a live card; swiped back out, the strip of open apps appears](docs/media/switch.webp)

No touchscreen? Everything works with a mouse, a touchpad and a keyboard, too, by [corners and keys](#mouse-and-keyboard).

## It moves like the original

Windows 8.1 felt alive because of how things moved: fast at first, then settling softly. metro11 doesn't imitate that by eye.

- **The original's numbers.** Curves, distances and durations come from [WinJS](https://github.com/winjs/winjs), the library Microsoft published for Windows 8's own apps. Sizes were measured from pictures of the real thing.
- **All of it.** Tiles arrive one after the other. They give a little when you press them. A tapped tile flips over and grows into its app; if the app is open already, it turns into a picture of its window as you left it.
- **Smooth when it's busy.** Animations run in Windows' own compositor, apart from metro11's own work.

![A finger pulls the app down from the top edge; it becomes a card, and dropped at the side it stands beside another app](docs/media/snap.webp)

## The tiles are alive

Windows 8.1's live tiles only worked for apps that were made for them, and most weren't. metro11 uses what your apps send already: their notifications.

![Tiles turn through their apps' notifications; a tile is held, and its menu lists all of them](docs/media/tiles.webp)

- **They take turns.** A tile shows its app's notifications one after the other, six seconds each, with the number at the bottom. A new one slides in as it arrives, but never under your finger.
- **Hold a tile, and they're all there.** Tap one to open it. The X dismisses one, *Clear notifications* all of that app's, in Windows' Notification Center, too.
- **A tap on the tile opens the app,** whatever it shows at that moment.
- **You decide.** *Turn live tile off* keeps an app's tile still. If you like, opening a tile clears its app's notifications. Small tiles show only the number.

metro11 reads the notifications on your PC, for the tiles alone. Their texts are never saved, logged or sent anywhere.

## Made for every day

**I use metro11 every day, on my own 2-in-1.** A new interface is only worth something if you can rely on it, so that came first here, not last.

- **Windows comes back as it was.** *Exit Windows 8 mode* gives you stock Windows 11 again, right away. Every Windows setting that metro11 touches is written down first and put back after.
- **It never traps you.** A watchdog looks after metro11. If it crashes, it's back in a second. If Start ever hangs, it's restarted in about three. Three crashes in five minutes, and Windows is put back as it was and metro11 stays off.
- **It keeps going** when Explorer restarts, when the PC sleeps, when you turn the screen or change its scale.
- **It stays out of the way.** One program of 1.5 MB, native on ARM64 and x64. While you work in an app it uses about 1% of one processor core.
- **It minds its own business.** No administrator rights, no account, no telemetry. metro11 never goes online.
- **It leaves your apps alone.** Nothing is loaded into them, and no Windows file is changed.

What it has to survive is written down: [a list of almost 200 situations](docs/checklists/robustness.md), tried one by one on a real 2-in-1, with the result next to each, also where it is still open.

## Windows 11 stays Windows 11

metro11 replaces how you get around, not what Windows can do. Its charms open the real thing.

| You want | You do |
| --- | --- |
| **Click to Do** | Hold the Start charm |
| **Windows Search** | The Search charm, or just type on Start |
| **Notification Center** | The Notifications charm |
| **Quick Settings, Wi-Fi, second screen** | The buttons in the Settings charm |
| **The touch keyboard** | The Keyboard charm, in any app |
| **Snap layouts, Task View** | As always. An app you snap stays snapped |

Win+E, Win+L, Win+Shift+S, Win+Tab and the rest mean what they always meant.

![The Settings charm over an app](docs/media/settings.png)

## No taskbar, if you like

One switch, *Hide the taskbar*, and it is gone completely: also when the mouse touches the bottom edge. It's off until you want it. What you needed the taskbar for has a place of its own by then:

| The taskbar's job | Where it is now |
| --- | --- |
| Switching between apps | The left edge: your last app, or the strip with all of them |
| Pinned apps | Start |
| Programs' icons, also the hidden ones | Beside the clock, whenever the charms are open. Tap, double-tap or hold them as before |
| Clock, network, battery | The clock box, bottom left. If you like, with the network's speed and the battery's percentage |
| Quick Settings, notifications, touch keyboard | The charms |
| A blinking app that wants you | It looks in from the left edge for a moment. Tap it, and you're there |

Switch it off, leave the mode or quit, and the taskbar is back.

*Not replaced:* unread numbers and progress bars on the buttons, the buttons' right-click menus, and dropping a file onto a button.

## Your apps, all of them

In Windows 8, only apps from the Store took part. Here every app is a full member: classic desktop programs (Win32), Store apps (UWP, WinUI), web apps, and on ARM the emulated ones as well. They all get a tile, open full screen, come in from the left edge, and stand side by side.

Dialogs, small tools and windows of a fixed size stay as they are. If an app doesn't want to fill the screen, metro11 doesn't fight it, and a list in its settings file names the programs it leaves alone.

![All Apps, in columns from A to Z](docs/media/all-apps.webp)

## What Windows 8.1 should have been

metro11 isn't a museum. It keeps what was good and mends what wasn't.

| Windows 8.1 | metro11 |
| --- | --- |
| Two worlds: Store apps here, the desktop there, and all desktop programs counted as one app | One world. Every window is an app of its own |
| A Share and a Devices charm that did little for desktop programs | A Notifications and a Keyboard charm that work everywhere |
| Miss a notification, and it was gone | Notification Center is one charm away |
| Running programs' icons only on the desktop's taskbar | Beside the clock, over any app |
| You couldn't leave it | One tap, and it's plain Windows 11 |

And when you turn the PC, everything turns with it: Start [in portrait](docs/media/portrait.png), and two apps one above the other, as they should be.

## Yours to set up

- Four tile sizes, named groups, drag and drop, and a zoomed-out view to put whole groups in order
- Windows 8.1's colours, or your own desktop picture behind the tiles
- Sizes for Start, the charms and the app strip, each for itself
- Your Start layout saved to a file, and loaded again on another PC
- *Open new window* in the menu of every app, or *Always open a new window*, tile by tile
- If you use [Windhawk](https://windhawk.net), a small mod that makes [Windows Search look like Windows 8.1's](src/mod/search-look.wh.cpp), with Windows' own results

![Start with its groups of tiles](docs/media/start.png)

## Get it

You need Windows 11 24H2 or newer.

1. Download [the latest release](https://github.com/ptrkhh/metro11/releases/latest): `arm64` for Snapdragon and other ARM PCs, `x64` for Intel and AMD.
2. Unzip it into a folder where it can stay, and start `metro11.exe`. Windows 8 mode begins at once.

That's all: one file, nothing to install. From then on metro11 starts when you sign in. Its icon in the taskbar has a menu with everything important: leave the mode, enter it again, sizes, quit.

**If Windows warns you:** the program isn't signed, so SmartScreen may ask first (*More info*, *Run anyway*). Smart App Control blocks unsigned programs without a choice; metro11 can't run while it is on.

**To get a newer version:** *Quit* in its menu, put the new file in the old one's place, and start it. Your Start and your settings stay.

**To get rid of it:** *Quit* in its menu, switch metro11 off under *Settings > Apps > Startup*, and delete the folder. Its own settings are in `%LOCALAPPDATA%\metro11`.

<details>
<summary>Build it yourself</summary>

1. Install [Visual Studio's Build Tools](https://visualstudio.microsoft.com/downloads/) with *Desktop development with C++*, including the tools for your processor.
2. In a PowerShell window:

   ```powershell
   git clone https://github.com/ptrkhh/metro11
   cd metro11
   powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -Arch arm64 -Config Release   # or: -Arch x64
   ```

3. Start `build\arm64-release\src\app\metro11.exe` (or `x64-release`).

</details>

## Mouse and keyboard

| Mouse or touchpad | |
| --- | --- |
| Bottom left corner | Start |
| Top left corner | Your last app; slide down for the strip |
| Right corners | The charms |
| Drag a title bar | Snap the app to a side, or take it to another monitor |
| Right-click a tile | Its menu: notifications, size, uninstall, unpin and more |
| Ctrl + wheel | Zoom out |

| Key | |
| --- | --- |
| Win | Start, and back to your app |
| Win+C | Charms |
| Win+I | The Settings charm |
| Win+Q | Search |
| Arrows, Enter, Esc | Get around in all of it |

The corners reach a little way along the edge; *Corner size* in the options sets how far. With several monitors they work on each one, also in the middle between two.

Clicks at the edges of the screen still go to your app: the scroll bar at the right, the tabs at the top, the X in the corner.

## What it can't do

It's a young project, and some things are out of reach. Better you read it here:

- **Programs running as administrator** aren't made full screen, and Windows doesn't let metro11 move some of them. While one is in front, the Windows key opens Windows' own Start.
- **Swiping up from the bottom edge** still opens Windows 11's Start. Windows has no setting for that one.
- **A tap on the outermost few pixels** at the left, right and top edge belongs to metro11, not to the app.
- **Very thin scroll bars** right at the edge can't be dragged with a finger; scrolling in the page works.
- **Several displays and the x64 version** have been tried much less than one display on ARM64.
- English only, and no screen reader support for metro11's own screens yet.

**Next:** programs that run as administrator, and an uninstall button.

## How it's made

About 20,000 lines of C++20, tests included, straight on Windows' own compositor, Direct2D and DirectWrite. No framework, no web view, nothing else to run beside it.

- [The design](docs/superpowers/specs/2026-12-05-metro11-design.md): what it should be, what it must never do, and who decided what
- [The build plans](docs/superpowers/plans/), one for each step, in order
- [The device checklist](docs/checklists/robustness.md) with its results
- [What we found out about edge swipes](docs/prototypes/edge-spike-findings.md) in Windows 11

Found something that doesn't work? [Open an issue](https://github.com/ptrkhh/metro11/issues), best with your Windows version and the app it happened in.

## Thanks

To Microsoft's Windows 8 team for the ideas, and for [WinJS](https://github.com/winjs/winjs) (MIT licence), where the motion values come from. To [Windhawk](https://windhawk.net) and the people who recreate Windows 8 with it.

metro11 has nothing to do with Microsoft and isn't supported by it. It contains no files of Windows 8: everything you see is drawn anew. Windows is a trademark of Microsoft.

<sub>In the clips and pictures, Start, the charms, the strip and the cards are metro11's own code at its real speed. The user, the notifications, the apps' windows and some of the icons are made up for them. The light circle is the finger.</sub>
