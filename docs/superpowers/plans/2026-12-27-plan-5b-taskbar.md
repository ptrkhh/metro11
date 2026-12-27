# metro11 Plan 5b: Without the taskbar

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** metro11 does what the user still needs the taskbar for, and then an option hides the taskbar completely:
- Five charms: Search, Notifications, Start, Keyboard, Settings. Holding Start opens Click to Do.
- The running programs' icons beside the clock box, with their own clicks and menus.
- The Windows key opens metro11's Start.
- An app that wants attention shows a sign.
- "Hide the taskbar", off at first.

**Architecture:** One module, `tray_host`, receives other programs' icons on a thread of its own and passes every message on to Explorer; `charms` shows them; one, `attention`, has the sign. What arrives, how a click is told to a program, where the icons lie and what a lone press of Win is are pure code in `metro11_core` with tests.

**Tech Stack:** as Plan 5. Nothing new to install.

**Spec:** `docs/superpowers/specs/2026-12-05-metro11-design.md`, sections 8, 9.2, 9.3, 9.4, 9.6, 11.

**How this plan is written:** as Plan 5. Pure logic comes with its tests and signatures. UI tasks give behaviour, values and interfaces; the design inside those limits is the implementer's.

## Decisions made before this plan

The user, 2026-12-24 to 2026-12-27:
- **Hiding is optional** [U]: a switch in the tray menu and in the Settings charm, off at first. Before it can be used, everything the taskbar is needed for is there without it.
- **Five charms** [U], an odd number, so that Start stays in the middle: Search, Notifications, Start, Keyboard (the touch keyboard), Settings.
- **Holding the Start charm opens Click to Do** [U].
- **Program icons beside the clock box** [U]: the clock stays where Windows 8 had it. metro11's own icon isn't among them: the Settings charm has all that its menu has.
- **An app that wants attention** [U]: a small sign at the left edge, where the strip comes from, and a mark on its picture in the strip.
- **The Windows key opens metro11's Start, by metro11's own keyboard hook** [U]. The Start redirect mod isn't built.
- **Not wanted** [U]: a sign for microphone, camera or location; a right-click menu on Start; recent files; a swipe from the bottom edge. Windows' own swipe from there still opens Windows 11's Start.
- **What goes with the taskbar** [U: "fine, nothing to worry about"]: unread numbers and progress bars on app buttons; the buttons' right-click menus; dragging a file onto a button to switch; the mark for new notifications at the clock.

What the taskbar does, and where that is without it:

| Taskbar | metro11 |
| --- | --- |
| Start button | Start charm, bottom-left corner, Win |
| Search, Task View | Search charm; Win+Tab, the switcher |
| Pinned apps, several windows of one app, "Show desktop" | Start's tiles, the switcher, the Desktop tile |
| A blinking button | the sign, and the mark in the strip |
| Program icons, also the hidden ones | beside the clock box |
| Touch keyboard | Keyboard charm |
| Input language, network, volume, battery | Settings charm's quick buttons; clock box |
| Notifications, calendar | Notifications charm |
| Second screen (Win+P) | Settings charm's quick buttons |

Tried by the user on the device, 2026-12-27, in a trial program (`.superpowers/keep/tray-trial`, git-ignored; its logs lie beside it):
- The taskbar stays hidden with `SWP_HIDEWINDOW` and a look every 100 ms. Windows showed it again 11 and 16 times within minutes; nobody saw it. Moving the mouse to the bottom doesn't bring it.
- Quick Settings, Notification Center, Win+P, the network list, the touch keyboard and Click to Do all work with it hidden. Win+P's panel is `ShellHost.exe`'s, Click to Do is `ClickToDo.exe`.
- All program icons arrive, react to a tap and to a hold, and open what is theirs near the icon, once three things are right: the icon's window says yes to `NIM_ADD` even though Explorer, which has the icon already, says no (else many programs never send the form in which they want their clicks); the version is also taken from `NIM_ADD`; and "where is my icon" gets our place.
- `HSHELL_FLASH` tells of every blinking window: 7 of 7.

Calls of this plan's own (each a [C] for the user to check on the device):
- **The icons' box:** as high as the clock box, three rows, 6 DIP to its right; a cell is 40 x 40 DIP, the icon in it 20. Where that would reach the bar, the box lies above the clock instead, as wide as the clock.
- **A tap** is a click, a hold or a right-click the menu, a double tap a double click. The mouse resting on an icon shows its text.
- **With the mouse,** the bar goes when the cursor leaves it, as before; the clock box and the icons stay 2 seconds longer, and as long as the cursor is on them.
- **The sign:** 76 x 72 DIP at the left edge, half way up, black like the bar, with the app's icon and an edge in Start's accent colour. 5 seconds, not counting time in which nobody touches the PC. A tap opens the app. Only while the taskbar is hidden: else Windows' own comes up. Not over a full-screen video or game.
- **The mark:** the name's band in the strip has the accent colour, until the app has been in front.
- **Win:** only a lone press, let go within 500 ms, is ours. Held longer it stays Windows' (Click to Do). While Windows 11's own Start is open, Win closes that.
- **Second screen** takes the place of the Settings pane's Notifications tile.

With the user's yes (2026-12-27) this plan is committed together with these changes of the spec: 8 (the Start redirect mod isn't built), 9.2 (the option), 9.3 (Win), 9.4 (five charms, the icons' box), 9.6 (the mark), 11 (hidden taskbar and recovery).

## Global Constraints

- Windows 11 24H2 and newer; ARM64 and x64 builds. Runs as a normal user, never elevated, no `uiAccess`, no network. One instance. Per-monitor DPI aware (v2).
- Failure even if it works: "Crashing or hanging Explorer (taskbar, desktop)." "Leaving Windows changed after exit, a crash loop, or removal."
- **Other programs' icon calls never wait for metro11's UI thread.** The icons' window has a thread of its own; it holds a lock only to copy.
- **Whatever arrives at the icons' window is untrusted:** sizes are checked before reading, texts are cut at their field's end, a window handle is only used after `IsWindow`.
- **Every message to the icons' window goes on to Explorer,** with a time limit of 2 s, and Explorer's answer comes back, except where this plan says otherwise.
- **The icons' window only exists while Explorer's taskbar does.** An Explorer that starts and finds a window of class `Shell_TrayWnd` may not become the desktop.
- Icon texts, window titles and pictures are never logged or stored. The log may name programs, as today.
- The UI thread never waits on another app's window: no `SendMessage` to one, titles by `InternalGetWindowText`, `ShowWindowAsync`, `PostMessage`.
- Win is never left down, and the Windows key is never dead: if metro11 can't take a press, Windows gets it.
- "Nothing on the UI thread takes more than 8 ms while a finger is down."
- A mouse, touchpad or pen click at an edge always reaches the app.
- The build prints no `warning C`; every test passes.

## Review Focus

1. **Explorer is safe:** restart it with the icons' window there; hang it; hang metro11. No program's `Shell_NotifyIcon` waits longer than it would with Explorer alone plus 2 s.
2. **The taskbar comes back** on every way out: the switch, the mode, Quit, a crash loop, a crash with the mode off at the next start.
3. **Nothing of ours finds our own window** when it looks for the taskbar.
4. **The right program gets the click,** also if icons came or went since the box was drawn.
5. **Win:** never stuck, never both Starts, every Win combination works as before.
6. **No regressions:** charms by touch, mouse and keyboard; Start under Search; the Settings pane under Windows' panels.

## File Structure

```
src/core/                       metro11_core: pure logic, CTest tests beside it
  taskbar.h/.cpp                Explorer's taskbar windows: find, show, hide (no test: Windows)
  tray_icons.h/.cpp (+_test)    what Shell_NotifyIcon sends; what a click sends back
  icon_box.h/.cpp (+_test)      where the icons lie beside or above the clock
  win_tap.h (+_test)            a press of the Windows key alone
  charms_layout.*               five charms
  settings.*                    + hideTaskbar
src/app/
  tray_host.h/.cpp              the icons' window, on its own thread
  charms.*                      five charms, the hold, the icons' box
  touch_keyboard.h/.cpp         shows or hides Windows' touch keyboard
  attention.h/.cpp              which windows want attention; the sign
  keys.*                        + the lone Win
  actions.*, pane.*, start.*, switcher.*, app.*, watchdog.*
```

The build and test command, in every task: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`. It must end with `100% tests passed` and print no `warning C`.

---

### Task 1: The rules

**Files:** create `src/core/tray_icons.*`, `icon_box.*`, `win_tap.h` and their tests; modify `src/core/CMakeLists.txt`. (`charms_layout.*` and its test, below, change in Task 3.)

```cpp
// tray_icons.h
struct TrayIcon {
    uint32_t window = 0, id = 0, callback = 0, version = 0;   // window: a handle, as 32 bits; callback: the message it wants
    GUID guid{};                                              // zero: none
    std::wstring tip;
    bool hidden = false;                                      // by the program itself (NIS_HIDDEN)
    std::shared_ptr<const Pixels> picture;                    // null: none yet, or it couldn't be drawn
    bool Shown() const;   // not hidden, wants clicks, and isn't one of Explorer's own old three (GUIDs 7820ae73-, 74-, 75-: volume, network, power)
};
class TrayIcons {
public:
    using Draw = std::function<std::shared_ptr<const Pixels>(uint32_t icon)>;   // the program's icon handle, only good now
    // What Shell_NotifyIcon sends: WM_COPYDATA with dwData 1. `explorer`: what Explorer answered; none: it didn't. Returns what to
    // answer the program: Explorer's answer (none: no), but yes to an added icon that Explorer says it has already. The list
    // follows the program either way.
    bool OnData(const void* data, size_t size, std::optional<bool> explorer, const Draw& draw);
    bool Drop(const std::function<bool(uint32_t window)>& alive);   // those whose window has gone. True: some
    const std::vector<TrayIcon>& All() const;                       // in the order they came
    unsigned Changes() const;   // goes up with every change that can be seen
private: ...
};
const TrayIcon* FindIcon(const std::vector<TrayIcon>& icons, uint32_t window, uint32_t id, const GUID& guid);   // by guid if that isn't zero
struct WhereQuestion { bool rightBottom = false; uint32_t window = 0, id = 0; GUID guid{}; };   // dwData 3: Shell_NotifyIconGetRect
std::optional<WhereQuestion> ParseWhere(const void* data, size_t size);
enum class IconClick { Tap, DoubleTap, Menu };
// What to post to the icon's window, as the message icon.callback, in this order. `at`: the icon's middle, on the screen.
std::vector<std::pair<WPARAM, LPARAM>> ClickMessages(const TrayIcon& icon, IconClick click, POINT at);

// icon_box.h: DIPs from the monitor's top-left
inline constexpr float kIconCell = 40, kIconBoxPad = 8, kIconBoxGap = 6;
inline constexpr int kIconRows = 3;
struct IconBox {
    float x = 0, y = 0, w = 0, h = 0;   // w 0: there is nothing to show
    bool beside = true;                 // else above the clock
    int columns = 0;
    D2D1_RECT_F Cell(int i) const;      // beside: down, then to the right; above: to the right, then down
    int At(float px, float py, int count) const;   // the icon there, or -1
};
IconBox PlaceIcons(int count, D2D1_RECT_F clock, float right);   // right: where the bar begins

// win_tap.h, all inline. The hook's thread only.
class WinTap {
public:
    static constexpr uint64_t kLongest = 500;   // ms: held longer, it is Windows'
    // Every real key. True: Win was let go just now, after a press of Win alone.
    bool OnKey(uint16_t vk, bool up, uint64_t now);
    void Spoil();   // it isn't alone: a key was down already as it was pressed
};
```

What `OnData` reads (packed, the same from 32- and 64-bit programs): `DWORD signature` (0x34753423), `DWORD message`, then `NOTIFYICONDATAW` as a 32-bit program has it: `size, window, id, flags, callback, icon` (DWORD each), `wchar_t tip[128]`, `DWORD state, stateMask`, `wchar_t info[256]`, `DWORD version`, `wchar_t title[64]`, `DWORD infoFlags`, `GUID guid`, `DWORD balloonIcon`: 956 bytes. Older programs send less: at least up to `tip` must be there, and nothing beyond `size` is read. `ParseWhere` reads `DWORD magic, message (1: left and top, 2: right and bottom), size, padding, window, id`, `GUID guid`.

- An icon is found by its GUID if the message has one (`NIF_GUID`), else by window and id. Found by GUID, it takes the message's window and id: the program may have started anew.
- `NIM_ADD`: it is ours now; the answer is yes if Explorer gave any answer: it says no when it has the icon already. `NIM_MODIFY`: an unknown one is taken only if Explorer said yes, for else the program must add it. `NIM_SETVERSION`: `version`. `NIM_DELETE`: it goes. To all but `NIM_ADD`, and to what isn't understood, the program gets Explorer's answer, also about icons we know: after a restart Explorer must be able to say no, so that programs add their icons again. If Explorer didn't answer, the answer is no.
- At most 256 icons.
- `version` is also taken from `NIM_ADD` and `NIM_MODIFY` if it is 3 or 4 and `NIF_INFO` isn't set (that field is a balloon's time otherwise).
- `ClickMessages`: Tap is `WM_LBUTTONDOWN`, `WM_LBUTTONUP`; DoubleTap `WM_LBUTTONDBLCLK`, `WM_LBUTTONUP`; both with `NIN_SELECT` after it from version 3 on. Menu is `WM_RBUTTONDOWN`, `WM_RBUTTONUP`, with `WM_CONTEXTMENU` after it from version 3 on. Version 4: `wParam` is `MAKEWPARAM(x, y)`, `lParam` `MAKELPARAM(message, id)`. Below: `wParam` the id, `lParam` the message.
- `CharmCenterY` and `CharmAt` take their middle from `kCharmCount`, which is 5.

- [ ] **Step 1:** Write the tests. They fail to compile.

```cpp
// tray_icons_test.cpp. Msg() builds a message as above: Msg(NIM_ADD, window, id, flags) with .callback, .tip, .version, .guid, .state ...; Draw is a
// function that returns a 1 x 1 picture and counts its calls.
TrayIcons t;
Msg add = Msg(NIM_ADD, 0x100, 7, NIF_MESSAGE | NIF_ICON | NIF_TIP);
add.callback = 0x8001; add.Tip(L"one");
CHECK(t.OnData(&add, sizeof add, false, draw));            // Explorer has it already and says no: yes all the same
CHECK(t.All().size() == 1 && t.All()[0].Shown() && t.All()[0].tip == L"one" && t.All()[0].version == 0 && draws == 1);
Msg v = Msg(NIM_SETVERSION, 0x100, 7, 0); v.version = 4;
CHECK(t.OnData(&v, sizeof v, true, draw) && t.All()[0].version == 4);
Msg tip = Msg(NIM_MODIFY, 0x100, 7, NIF_TIP); tip.Tip(L"two");
const unsigned before = t.Changes();
CHECK(t.OnData(&tip, sizeof tip, true, draw) && t.All()[0].tip == L"two" && t.Changes() != before && draws == 1);
Msg balloon = Msg(NIM_MODIFY, 0x100, 7, NIF_INFO); balloon.version = 3;   // the time of a balloon, not a version
CHECK(t.OnData(&balloon, sizeof balloon, true, draw) && t.All()[0].version == 4);
Msg stranger = Msg(NIM_MODIFY, 0x200, 1, NIF_MESSAGE | NIF_ICON); stranger.callback = 0x8002;
CHECK(!t.OnData(&stranger, sizeof stranger, false, draw) && t.All().size() == 1);   // it must be added
CHECK(t.OnData(&stranger, sizeof stranger, true, draw) && t.All().size() == 2);     // Explorer had it from before metro11
Msg hide = Msg(NIM_MODIFY, 0x200, 1, NIF_STATE); hide.state = hide.stateMask = NIS_HIDDEN;
CHECK(t.OnData(&hide, sizeof hide, true, draw) && !t.All()[1].Shown());
Msg g = Msg(NIM_ADD, 0x300, 1, NIF_MESSAGE | NIF_GUID); g.callback = 1; g.guid = kSome; g.version = 4;
CHECK(t.OnData(&g, sizeof g, true, draw) && t.All()[2].version == 4);
g.window = 0x301; g.id = 2;                                 // the program started anew
CHECK(t.OnData(&g, sizeof g, true, draw) && t.All().size() == 3 && t.All()[2].window == 0x301 && t.All()[2].id == 2);
Msg old = Msg(NIM_ADD, 0x400, 1, NIF_MESSAGE | NIF_GUID); old.callback = 1; old.guid = {0x7820ae73, 0x23e3, 0x4229, {0x82, 0xc1, 0xe4, 0x1c, 0xb6, 0x7d, 0x5b, 0x9c}};
CHECK(t.OnData(&old, sizeof old, true, draw) && !t.All()[3].Shown());   // Explorer's old volume icon
CHECK(t.OnData(&add, 8 + 24 - 1, true, draw) && !t.OnData(&add, 4, false, draw) && !t.OnData(nullptr, 0, false, draw));   // too short: Explorer's answer
Msg endless = Msg(NIM_ADD, 0x500, 1, NIF_MESSAGE | NIF_TIP); endless.callback = 1; std::fill(std::begin(endless.tip), std::end(endless.tip), L'x');
CHECK(t.OnData(&endless, sizeof endless, true, draw) && t.All().back().tip.size() == 128);
CHECK(t.OnData(&endless, 8 + 24 + 20, true, draw) && t.All().back().tip.size() == 10);   // a short one: only what is there
Msg del = Msg(NIM_DELETE, 0x100, 7, 0);
CHECK(t.OnData(&del, sizeof del, true, draw) && !t.OnData(&del, sizeof del, false, draw));
TrayIcons u;                                                // Explorer's no is passed on, and none counts as no; the list follows all the same
CHECK(u.OnData(&add, sizeof add, false, draw) && !u.OnData(&v, sizeof v, false, draw) && u.All()[0].version == 4);
CHECK(!u.OnData(&del, sizeof del, false, draw) && u.All().empty());
CHECK(!u.OnData(&add, sizeof add, std::nullopt, draw) && u.All().size() == 1);
CHECK(t.Drop([](uint32_t w) { return w != 0x200; }) && !t.Drop([](uint32_t) { return true; }));
// clicks
TrayIcon i{.window = 1, .id = 7, .callback = 0x8001};
using P = std::pair<WPARAM, LPARAM>;
CHECK((ClickMessages(i, IconClick::Tap, {500, 900}) == std::vector<P>{{7, WM_LBUTTONDOWN}, {7, WM_LBUTTONUP}}));
i.version = 3;
CHECK((ClickMessages(i, IconClick::Menu, {500, 900}) == std::vector<P>{{7, WM_RBUTTONDOWN}, {7, WM_RBUTTONUP}, {7, WM_CONTEXTMENU}}));
i.version = 4;
const WPARAM at = MAKEWPARAM(500, 900);
CHECK((ClickMessages(i, IconClick::DoubleTap, {500, 900}) == std::vector<P>{{at, MAKELPARAM(WM_LBUTTONDBLCLK, 7)}, {at, MAKELPARAM(WM_LBUTTONUP, 7)}, {at, MAKELPARAM(NIN_SELECT, 7)}}));
// icon_box_test.cpp
const D2D1_RECT_F clock{48, 784, 438, 904};
CHECK(PlaceIcons(0, clock, 1450).w == 0);
const IconBox b = PlaceIcons(9, clock, 1450);
CHECK(b.beside && b.x == 444 && b.y == 784 && b.w == 136 && b.h == 120 && b.columns == 3);
CHECK(b.Cell(0).left == 452 && b.Cell(0).top == 784 && b.Cell(2).top == 864 && b.Cell(3).left == 492 && b.Cell(3).top == 784);
CHECK(b.At(500, 790, 9) == 3 && b.At(446, 790, 9) == -1 && b.At(500, 780, 9) == -1);
CHECK(PlaceIcons(10, clock, 1450).columns == 4 && PlaceIcons(10, clock, 1450).At(580, 870, 10) == -1);   // an empty cell
const IconBox a = PlaceIcons(12, clock, 599);                        // portrait, large: no room beside
CHECK(!a.beside && a.x == 48 && a.w == 390 && a.columns == 9 && a.h == 88 && a.y == 784 - 6 - 88);
CHECK(a.Cell(0).left == 56 && a.Cell(0).top == a.y + 4 && a.Cell(9).left == 56 && a.Cell(9).top == a.y + 44);
// win_tap_test.cpp
WinTap w;
CHECK(!w.OnKey(VK_LWIN, false, 0) && w.OnKey(VK_LWIN, true, 100));
CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey(VK_LWIN, false, 300) && w.OnKey(VK_LWIN, true, 400));   // it repeats while it is held
CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey(VK_LWIN, true, 501));                                  // held: Windows'
CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey('E', false, 50) && !w.OnKey('E', true, 90) && !w.OnKey(VK_LWIN, true, 100));
CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey(VK_RWIN, false, 50) && !w.OnKey(VK_RWIN, true, 90) && !w.OnKey(VK_LWIN, true, 100));
CHECK(!w.OnKey('E', true, 0) && !w.OnKey(VK_LWIN, true, 10));                                        // never saw it pressed
CHECK(!w.OnKey(VK_LWIN, false, 0)); w.Spoil(); CHECK(!w.OnKey(VK_LWIN, true, 100));
CHECK(!w.OnKey(VK_RWIN, false, 200) && w.OnKey(VK_RWIN, true, 300));                                 // the next press counts again
// charms_layout_test.cpp
CHECK(CharmCenterY(2, 800, 100) == 400);   // Start in the middle
CHECK(CharmCenterY(0, 800, 100) == 200 && CharmCenterY(4, 800, 100) == 600);
CHECK(CharmAt(400, 800, 100) == 2 && CharmAt(160, 800, 100) == 0 && CharmAt(649, 800, 100) == 4);
CHECK(CharmAt(140, 800, 100) == -1 && CharmAt(660, 800, 100) == -1);
```

- [ ] **Step 2:** Write the code, all but `charms_layout.*`: that one and its test change in Task 3, together with the bar. All tests pass. Commit: `feat: what programs say about their icons, and what a click says back`.

### Task 2: The icons arrive

**Files:** create `src/core/taskbar.*`, `src/app/tray_host.*`; modify `src/core/system.cpp`, `src/app/app.cpp`, `start_tip.cpp`, `windows.cpp`, both `CMakeLists.txt`.

```cpp
// taskbar.h (metro11_core): Explorer's own taskbars. Never waits on Explorer.
inline constexpr wchar_t kIconsWindowName[] = L"metro11 icons";   // the title of our own window of that class (tray_host.cpp): never found here
HWND FindTaskbar();             // the primary display's; null: Explorer isn't running, or isn't ready
void ShowTaskbars(bool show);   // all displays'
// tray_host.h
inline constexpr UINT kIconsMessage = WM_APP + 13;   // posted to the app's window when something that can be seen changed; never a second one before IconsNow
void StartTrayHost(HWND app);
void StopTrayHost();
std::vector<TrayIcon> IconsNow();                      // those to show. UI thread
struct IconPlace { uint32_t window, id; GUID guid; RECT px; };
void SetIconPlaces(std::vector<IconPlace> places);     // where they are on the screen: programs ask. Kept until the next call
// Tells the program, as Explorer would. False: it has gone, or Windows refused.
bool ClickIcon(const TrayIcon& icon, IconClick click, POINT at);
```

- `FindTaskbar` goes through the windows of class `Shell_TrayWnd` and leaves out the one with our title (`InternalGetWindowText`). Every `FindWindowW(L"Shell_TrayWnd", ...)` in `src/` becomes `FindTaskbar()`. `IsView` in `windows.cpp` keeps its class names: ours is never in front.
- `ShowTaskbars` is the trial's `ShowBars`: `SetWindowPos` with `SWP_ASYNCWINDOWPOS`, `HWND_TOPMOST` to show and `HWND_BOTTOM` to hide, only for windows that aren't as asked. For now nothing calls it with false.
- **The icons' window** is the trial's (`TrayProc`, `Collect`, `WatchTray` in `.superpowers/keep/tray-trial/tray-trial.cpp`), on a thread with its own message loop, from `StartModeUi` to `StopModeUi`:
  - Class `Shell_TrayWnd`, title `kIconsWindowName`, `WS_POPUP`, `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE`, never visible, with the place and size of Explorer's: some programs put their windows beside it. `ChangeWindowMessageFilterEx` lets `WM_COPYDATA` in from sandboxed programs.
  - A 100 ms timer on that thread: if `FindTaskbar()` is null, the window is destroyed at once, and made anew when Explorer's is back; if it isn't the first of its class any more, it is raised; its place follows; every 2 s, `Drop` with `IsWindow`.
  - A second after it was made, `TaskbarCreated` is posted (`SendNotifyMessageW`) to every top-level window except metro11's own process: programs then add their icons again. The list is kept meanwhile.
  - `WM_COPYDATA`, `WM_ACTIVATEAPP`, `WM_COMMAND` and everything from `WM_USER` on goes to Explorer first (`SendMessageTimeoutW`, `SMTO_ABORTIFHUNG`, 2000 ms); then `OnData` with its answer.
  - "Where is my icon" (dwData 3) gets our place if the program was clicked in our box within the last 5 s, or while the taskbar is hidden; else it goes on to Explorer. No place known: on to Explorer.
  - The program's icon is drawn into `Pixels` at once, on that thread, at its own size (`GetIconInfo`, `DrawIconEx` into a 32-bit DIB; an icon without alpha gets it from its mask).
  - Icons of metro11's own process are taken like all, but `IconsNow` leaves them out.
- `ClickIcon`: `IsWindow`, `AllowSetForegroundWindow(pid)`, the cursor put on `at` (`SetCursorPos`: older programs open their menu at the cursor, which a finger doesn't move), then `PostMessageW` for each of `ClickMessages`. The log names program, click, version, and whether it was sent.
- The log has one line per icon that comes or goes: the program's name, version, whether it is shown.

- [ ] **Step 1:** Build it. All tests pass.
- [ ] **Step 2:** A test program (`.superpowers/keep/`, git-ignored) draws icons with and without alpha, 16, 20, 24 and 32 pixels large, through the host's drawing code and saves a picture: right colours, no black squares. It makes no window of class `Shell_TrayWnd`.
- [ ] **Step 3:** Commit: `feat: metro11 receives the programs' icons`.

### Task 3: Five charms

**Files:** `src/core/charms_layout.*` (from Task 1), create `src/app/touch_keyboard.*`; modify `src/app/charms.cpp`, `actions.*`, `pane.*`, `start.cpp`, `look.h`.

- The bar: Search, Notifications (`glyph::kNotifications`), Start, Keyboard (`glyph::kKeyboard`), Settings. All else as before: pitch, hint, keys, highlight.
- `Action::Keyboard` is the input language today; it becomes `Action::Language`, and the new `Action::TouchKeyboard` is the charm's. New too: `Action::Project` (Win+P, with `KeepPaneForWindowsPanel`), `Action::ClickToDo`.
- **Keyboard:** the bar closes, the foreground goes back to the app, or to Start if that is open, and 250 ms later Windows is asked (`ITipInvocation::Toggle(GetDesktopWindow())`; CLSID 4ce576fa-83dc-4f88-951c-9d0782b4e376, IID 37c994e7-432b-4834-a2f7-dce1f13b834b), as in the trial's `ToggleKeyboard`. On a thread of its own: `CoCreateInstance` starts a program there. If it fails, a notice.
- **Notifications:** as the pane's tile did. Start stays open under it, and under Quick Settings and the like: `StaysUnder` in `start.cpp` includes `IsWindowsPanel`.
- **Holding Start:** 500 ms (`look::kHoldMs`) within `look::kTapSlop`, by finger, pen or the mouse's first button: the bar and the clock go at once (`CloseCharms(false)`), and 100 ms later, with the next frame on the screen, `ms-clicktodo:` opens. Lifting the finger then does nothing. Where Windows doesn't have that address (`AssocQueryStringW` finds no handler; looked up once), a hold is a tap. Start stays open under Click to Do (`ClickToDo.exe`).
- The Settings pane: "Second screen" (`glyph::kProject`, 0xEBC6) in place of Notifications.

- [ ] **Step 1:** Tests: `charms_layout_test.cpp` from Task 1. Build it. All tests pass.
- [ ] **Step 2:** Pictures of the bar at 100%, 120% and 140% on 1536 x 960 and 960 x 1536 from a harness: "Notifications" (82 of the bar's 86 DIP) isn't cut off. Commit: `feat: five charms, and Click to Do by holding Start`.

### Task 4: The icons beside the clock

**Files:** `src/app/charms.*`, `corners.cpp`, `start.cpp`, `look.h`, `app.cpp`.

- A box of the clock's colour, placed by `PlaceIcons` with the monitor's DIPs at the Charms size. It fades in and out with the clock. No icons: no box.
- An icon is drawn at its own size in pixels if that is 16 to 24 DIP, else scaled to 20. Under the finger or the mouse its cell has the charms' `kPressed` or `kHover`.
- Tap, double tap (the second press within `GetDoubleClickTime` on the same icon), hold (500 ms) and right-click: `ClickIcon` with the icon's middle. It is found anew by window, id and GUID right then: if it has gone, nothing happens.
- The press doesn't take the foreground. The bar closes when the program's window or menu takes it, as with any other; the box goes with it. If nothing comes, all stays.
- Start stays open under a program's menu or small window: a window of the clicked program that isn't switchable (`SwitchableOf` is null), for as long as that has the foreground. A switchable one closes Start, as today.
- The list changes while the box is open (`kIconsMessage`): it is drawn anew, at most every 250 ms, never while a press is on it.
- The mouse resting on an icon for 500 ms: its text in a small box of the clock's colour above it, within the screen, at most 400 DIP wide, in as many lines as it has. It goes with the cursor.
- **With the mouse:** when the cursor leaves the bar, the bar goes as before. The clock and the icons stay for 2 s, and while the cursor is on either of them; from leaving them, 0.5 s. A click elsewhere, a key, a touch or another window in front: at once.
- Keyboard, in a bar opened with Win+C: Left goes to the first icon, Up, Down, Left, Right between them, right of the last column back to the charms; Enter is a tap, the menu key or Shift+F10 the menu.
- `SetIconPlaces` with every layout of the box. `CloseEverything` closes it.

- [ ] **Step 1:** Build it. All tests pass.
- [ ] **Step 2:** Pictures from a harness with 0, 1, 9, 12 and 40 made-up icons, in landscape and portrait, at the three sizes. Commit: `feat: the programs' icons beside the clock`.

### Task 5: The Windows key

**Files:** `src/app/keys.*`, `app.cpp`, `start.*`, `pane.*`.

- `Shortcut::Start`. The hook gives every real key to `WinTap`, after `KeyHold`. As Win goes down with Ctrl, Shift or Alt down already: `Spoil`. The foreground window is noted then.
- `OnKey` says true, the foreground window is still the same, and the app isn't hung (`IsHungAppWindow(g_target)`): the release is taken (return 1), and in one `SendInput` go 0xE8 down, 0xE8 up and the release of that same Win key; then `Shortcut::Start` is posted. If `SendInput` doesn't take all three, the release isn't taken: Windows' Start opens.
- In the app: if Windows 11's Start is in front (`StartMenuExperienceHost.exe`), one injected press of Win closes it. If Windows Search lies over our open Start, Search goes and Start stays. Else `StartToggle` on the foreground window's monitor.
- Known limits: with an administrator's window in front, and from the touch keyboard's own Windows key, Windows 11's Start opens.

- [ ] **Step 1:** Build it. All tests pass. The implementer doesn't run it: it hooks the keyboard. Commit: `feat: the Windows key opens Start`.
- [ ] **Step 2:** All four builds pass. Copy to `build/try-next15` and give it to the user with a short list of what to try. Go on meanwhile.

### Task 6: An app wants attention

**Files:** create `src/app/attention.*`; modify `switcher.cpp`, `app.cpp`, `edges.cpp`, `look.h`.

```cpp
// UI thread only.
void StartAttention(HWND app);                          // RegisterShellHookWindow; the message is RegisterWindowMessageW(L"SHELLHOOK")
void StopAttention();
bool OnShellHook(UINT msg, WPARAM wp, LPARAM lp);       // from the app's window. True: it was one
bool WantsAttention(HWND w);                            // for the strip's mark
void AttentionForeground(HWND w);                       // the foreground hook's: that app has been seen
void PollAttention();                                   // every ~50 ms
void CloseAttention();                                  // the sign goes at once
```

- `HSHELL_FLASH` (0x8006) with a window: `SwitchableOf` it. None, or the one in front while Start is closed: nothing. Else it wants attention, until it has been in front or has closed.
- The strip: its picture's band has Start's accent colour instead of `kSwitcherBandColor`, with `ButtonTextColor` for the name; it changes in an open strip too.
- The sign, only while the taskbar is hidden (Task 7's option; until then never, except in the harness): `kSignWidth` 76, `kSignHeight` 72, `kSignEdge` 4, `kSignIcon` 32, at the left edge, half way up, on the monitor of the window in front. It slides in as the strip does (`kEdgeUiMs`), and out.
  - 5 s, in which time without any input (`GetLastInputInfo` older than 1 s) doesn't count. It takes no foreground.
  - A window that goes on blinking doesn't bring it again: only a message that comes more than 3 s after the last one of that window.
  - Another app's takes its place. An open strip, a swipe, a full-screen program (`SHQueryUserNotificationState`: `QUNS_BUSY`, `QUNS_RUNNING_D3D_FULL_SCREEN`, `QUNS_PRESENTATION_MODE`): no sign; the mark stays.
  - A tap goes to the app as a tap in the strip does. A drag to the left, or a right-click, sends it away.
  - The icon is the window's own (`GCLP_HICON`, or its program's from the app list), never asked for with `SendMessage`.
- `RaiseEdges` keeps the sign over the left strip. `CloseEverything` closes it.

- [ ] **Step 1:** Build it. All tests pass. A harness with a window of its own that blinks (`FlashWindowEx`) shows sign and mark; pictures of both. Commit: `feat: a sign for an app that wants attention`.

### Task 7: Hide the taskbar

**Files:** `src/core/settings.*` and test, `src/app/app.cpp`, `pane.cpp`, `watchdog.cpp`, `attention.cpp`.

- `bool hideTaskbar = false` in `Settings`, `"hideTaskbar"` in settings.json.
- `Options()` gets "Hide the taskbar" with Off and On, as the last one but the right edge's width, so the tray menu and the Options page both have it; `kPages`' height for Options grows by one row.
- While the mode is on and it is set, the 50 ms poll calls `ShowTaskbars(false)` (it does nothing to windows that are hidden). `bool TaskbarHidden()` for the sign and for "where is my icon".
- `ShowTaskbars(true)`: as it is switched off, in `ExitModeNow`, in `QuitNow`, in the watchdog's `GiveUp`, and at a start with the mode off. Auto-hide itself stays as the mode has it.
- After an app crash the taskbar stays hidden for the second until the watchdog has started metro11 again. If both processes are killed, Windows shows it again by itself before long (measured: within seconds to a minute).

- [ ] **Step 1:** Tests: `hideTaskbar` in settings.json: saved, read, missing, of the wrong type.
- [ ] **Step 2:** Build it. All four builds pass. A picture of the Options page at the three sizes. Commit: `feat: an option hides the taskbar`.
- [ ] **Step 3:** Copy to `build/try-next16` and give it to the user with what to try.

### Task 8: Wrap up

- [ ] **Step 1:** The checklist (`docs/checklists/robustness.md`) gets rows for: each icon's tap, hold, double tap, by finger and mouse; icons that come, change and go while the box is open; Explorer restarted, with the icons' window there and with the taskbar hidden (it comes back as the desktop, and the icons too); metro11 killed, and killed three times; the mode ended, Quit, sign-out with the taskbar hidden; an administrator's program with an icon; Win alone, held, with every combination used, with Search, Windows' Start and an administrator's window in front; two displays; portrait; the sign while away, over a video, with two apps; the touch keyboard over an app and over Start.
- [ ] **Step 2:** The whole plan is reviewed; what must be fixed is fixed. All four builds pass, x64 too.
- [ ] **Step 3:** The spec and this plan say what was built. Ask the user before the push.

## Found while building

- Windows can tell late which window has come to the front: 5 s, for OneDrive's list over Start. So the poll looks too, every 50 ms (`core/foreground_news.h`).
- An Explorer that is busy still does what it was told before: a hide of an app that has ended can come after the watchdog's show. So the first show of each run, and the watchdog's, always goes out.
- A program sends its icon's messages through metro11, and Explorer's no has to reach it: only then does it add the icon again after a restart of Explorer. What Explorer missed while it was busy is asked for again.
- While one of Windows' own panels is open (Quick Settings, Win+P, the tray's menu), Explorer's taskbar lies above all normal windows, also hidden, and gets the programs' messages itself. So nobody is asked for icons then, and once it is over they are asked again. The mode entered from the tray's menu had 3 icons of 8.
- The mouse had to go within 8 DIP of the edge before the bar opened; pointing at a charm now does it too.

## Self-review

- **Spec coverage:** 8 (mod): Task 5. 9.2: Tasks 2 and 7. 9.3 Win: Task 5. 9.4: Tasks 3 and 4. 9.6 mark: Task 6. 11: Tasks 2, 7, 8.
- **Order:** nothing hides the taskbar before Task 7, when all that replaces it has been tried.
