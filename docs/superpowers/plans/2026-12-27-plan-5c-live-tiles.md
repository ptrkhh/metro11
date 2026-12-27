# metro11 Plan 5c: Notifications on the tiles

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Start's tiles come alive as in Windows 8.1. Each shows its app's notifications, those in Windows' Notification Center, one after the other. The tile's menu lists them all: a tap opens one, an X dismisses one, "Clear notifications" dismisses all of that app's.

**Architecture:** One module, `notifications`, reads them on a thread of its own, removes and opens them; `live_tiles` moves what the tiles show; the menu gets a part that scrolls. What a notification says, whose tile it belongs to and which face comes next are pure code in `metro11_core` with tests.

**Tech Stack:** as Plan 5b, and `winsqlite3`, the SQLite that is part of Windows. Nothing to install.

**Spec:** `docs/superpowers/specs/2026-12-05-metro11-design.md`, sections 4, 9.5, 10.

**When:** after Plan 5b, before Plan 6. **How this plan is written:** as Plan 5b.

## Decisions made before this plan

The user, 2026-12-27:
- **Notifications on the tiles** [U], with Windows 8's playful motion; several take turns. This ends the spec's "Tiles are static".
- **All of them take turns** [U], not only the newest five as in Windows 8.1; **6 seconds each** [U]; **the app's icon stays one of the faces** [U].
- **The tile's menu lists all of them** [U] (Windows keeps 20 for each app); that part scrolls. A tap opens that one [U]; each can be dismissed by itself [U].
- **"Clear notifications"** [U]: only that app's, and in Windows' own list too.
- **On for all apps; "Turn live tile off" in each tile's menu** [U].
- **Small tiles show only the number** [U].
- **A tap on the tile opens the app** [U], whatever it shows.
- **The look and the motion of the mockup** [U] (`build/mockup-tiles/index.html`, git-ignored).

Measured on the device, 2026-12-27 (`.superpowers/keep/notif-probe`, git-ignored; it prints no texts):
- `UserNotificationListener` works for a program without a package, but slowly: 0.3 s for the list of 68, 0.9 s more for their texts, each time. `NotificationChanged` can't be used (0x80070490).
- Windows' own database, `%LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db`, opened read-only: 45 ms for all, 68 of 68 found by the listener's ids. It also has each one's XML, so what it opens, which the listener doesn't tell. Another program's change shows in `PRAGMA data_version` (0.4 ms a look).
- A text can be only a name in braces, `{title}`; its value lies in the database's table `NotificationData`. The listener fills it in, the XML doesn't.
- `RemoveNotification` removes one from Notification Center and from the app's history. It returns after 60 ms, and the database doesn't have it any more then.
- Whose tile it is can't always be told by the id: some programs send under another id than their entry in the Apps folder has. Here the id, Edge's rule or the name in the registry found the tile of all 5 senders that have one; the listener's names aren't needed.
- An app's activator is named in one of three places: `AppUserModelId` in the registry (here 2 programs in the user's part, 4 in the machine's), its Start menu shortcut (7; the Apps folder doesn't pass it on), or its package's manifest (6, one of them Edge's).
- Many notifications carry nothing about what they open. Windows then just tells the app, and a program that isn't its sender can only open the app.

From Microsoft:
- WinJS's `createPeekAnimation`: 2000 ms, `cubic-bezier(0.1, 0.9, 0.2, 1)`.
- Tile templates of Windows 8.1 (`TileSquareText02`, `TileWideText09`, `TileSquare310x310TextList03`): text 20 DIP from the left; a light header, then lines of 20 DIP: three on a medium tile, four on a wide one; on a large one, three notifications with two lines each. Here a wide one has three too, as in the mockup: the name lies below them.

Calls of this plan's own (each a [C] for the user to check on the device):
- **A new notification** slides in at once, wherever the turns are, and the turns go on from there. One dismissed elsewhere is gone at the next face. As Start opens nothing slides in: what is new since the last time is each tile's next face, at that tile's own moment.
- **Each tile has a moment of its own,** so that they don't all move together.
- **Only while Start can be seen.** Closed, metro11 looks at nothing and moves nothing. The tiles have what was there last until the first look is done, within a blink of opening.
- **The number** at the bottom right is how many there are, "99+" above 99.
- **In the menu** each has a header, its time ("now", "7 min", "3 h", "2 d"), one line of text and an X. Opened or dismissed, it is gone from the list. After an X the menu stays open.
- **A tile that is switched off** is as before this plan, also its menu, but for "Turn live tile on" (as in the mockup). The Desktop tile has no such item.
- **Opening one** looks like opening the app: the tile flips, and Start closes.
- **Zoomed out and while a tile is dragged** each tile stays at the face it has. **With Windows' "Animation effects" off** the newest stays, and a new one takes its place without moving.
- **Several tiles of one app** show the same.
- **The database is Windows' own and undocumented.** Can't it be read, or does it look different after an update, the tiles are as before, and the log says so once.

With the user's yes this plan is committed together with these changes of the spec: 4 (live tiles are no non-goal any more), 9.5 (the tiles, the menu, `"liveOff"` in the layout file), 10 (the motion). Plan 1's list gets this plan.

## Global Constraints

- Windows 11 24H2 and newer; ARM64 and x64 builds. Runs as a normal user, never elevated, no `uiAccess`, no network. One instance. Per-monitor DPI aware (v2).
- **Texts of notifications are never logged or stored,** nor what they open. The log may name programs, as today, and count.
- **Windows' setting counts:** if `UserNotificationListener::GetAccessStatus` isn't Allowed, no notification is read.
- **The database is only ever opened read-only.** Nothing is written into it, no lock is held longer than one query.
- **What a notification says is untrusted:** any length, any characters, XML that doesn't parse. Texts are cut at 200 characters; at most 1000 notifications are read (Windows keeps 20 for each sender).
- **What it opens is untrusted:** only an address with a scheme that isn't `file` or `shell`, by `LaunchUriAsync`, or its own app's activator, which runs as a program of its own (`CLSCTX_LOCAL_SERVER`) and is never loaded into metro11. Never a path or a command.
- The UI thread never waits for the database, the listener or another program.
- "Nothing on the UI thread takes more than 8 ms while a finger is down."
- Commit messages, code and tests name no program, folder or account of the user's.

## Files

| File | What |
| --- | --- |
| `src/core/toast.h/.cpp`, `toast_test.cpp` (new) | a notification from its XML; whose tile it belongs to |
| `src/core/tile_turns.h/.cpp`, `tile_turns_test.cpp` (new) | which face a tile shows next |
| `src/core/start_layout.*` | `Tile::liveOff` |
| `src/app/notifications.h/.cpp` (new) | reads, removes, opens |
| `src/app/live_tiles.h/.cpp` (new) | the faces and their motion |
| `src/app/start_view.*`, `ui.*` | a tile's name and number apart from its icon; text that wraps (`ui::Text` never does) |
| `src/app/menu.*`, `scroller.*` | the part that scrolls; `Scroller` also up and down |
| `src/app/start_edit.cpp`, `start.*`, `app.cpp`, `look.h`, `motion.h` | the menu's items; the messages; values |

---

### Task 1: What a notification says, and which face comes next (core)

**Interfaces, produced:**

```cpp
// toast.h
struct Note {
    uint32_t id = 0;              // Windows' id: RemoveNotification takes it
    std::wstring app;             // the sender's AppUserModelId
    std::wstring appName;         // its display name; empty: unknown, or the Apps folder has the sender itself, so only its id counts
    std::wstring header, text;    // the first line; the others, one space between them and for each line break. Never logged
    int64_t arrived = 0;          // Unix time
    enum class Opens { App, Address, Activator } opens = Opens::App;
    std::wstring launch;          // Address: the address. Activator: the arguments; can be empty
    bool operator==(const Note&) const = default;
};
using NoteData = std::map<std::wstring, std::wstring>;   // NotificationData's: a text that is just {key} has that value
std::optional<Note> ParseToast(std::wstring_view xml, const NoteData& data = {});   // none: no XML, no toast, or it says nothing
int64_t UnixOfFileTime(int64_t fileTime);
// Whose notification: the tile's id is the sender's. Edge's own and its websites': Edge's tile. Else the display names are the same.
bool BelongsTo(const Note& note, std::wstring_view tileApp, std::wstring_view tileName);

// tile_turns.h
struct Turns {   // faces: 0 is the icon; then the notifications, newest first, `each` on a face
    int each = 1;            // a large tile's is 3
    size_t face = 0;
    size_t Faces(size_t notes) const;                       // small tiles aren't asked
    void Next(size_t notes);                                // from the last back to the icon
    void Arrived(size_t added);                             // new ones at the front: the first face with a notification
    void Changed(size_t notes);                             // some went: the same face, or the icon if there is none
};
```

- [ ] **Step 1: Failing tests.**

```cpp
// toast_test.cpp
const auto t = ParseToast(L"<toast launch=\"a&amp;b\"><visual><binding template=\"ToastGeneric\"><text>One</text>"
                          L"<text> Two\n lines </text><text>Three</text><text placement=\"attribution\">via x</text></binding></visual></toast>");
CHECK(t && t->header == L"One" && t->text == L"Two lines Three");   // no attribution; a line break is one space
CHECK(t->opens == Note::Opens::Activator && t->launch == L"a&b");
const std::wstring bound = L"<toast><visual><binding><text>{title}</text><text>{x}</text></binding></visual></toast>";
CHECK(ParseToast(bound, {{L"title", L"Ready"}})->header == L"Ready" && ParseToast(bound, {{L"title", L"Ready"}})->text == L"{x}");
CHECK(ParseToast(L"<toast activationType=\"protocol\" launch=\"mail:1\"><visual><binding><text>x</text></binding></visual></toast>")->opens == Note::Opens::Address);
for (const wchar_t* no : {L"file:///c:/x.exe", L"C:\\x.exe", L"shell:AppsFolder\\x", L"no address"})
    CHECK(ParseToast(L"<toast activationType=\"protocol\" launch=\"" + std::wstring(no) + L"\"><visual><binding><text>x</text></binding></visual></toast>")->opens == Note::Opens::App);
CHECK(ParseToast(L"<toast><visual><binding><text>x</text></binding></visual></toast>")->opens == Note::Opens::Activator);   // without arguments
CHECK(!ParseToast(L"") && !ParseToast(L"<toast") && !ParseToast(L"<tile/>") && !ParseToast(L"<toast><visual/></toast>"));
CHECK(ParseToast(L"<toast><visual><binding><text>" + std::wstring(5000, L'x') + L"</text></binding></visual></toast>")->header.size() == 200);
CHECK(UnixOfFileTime(116444736000000000) == 0 && UnixOfFileTime(116444736010000000) == 1);
Note n{.app = L"Some.App_1!App", .appName = L"Some App"};
CHECK(BelongsTo(n, L"some.app_1!app", L"Other") && BelongsTo(n, L"D:\\x\\some.exe", L"some app"));
CHECK(!BelongsTo(n, L"Else_1!App", L"Else") && !BelongsTo(Note{.app = L"a"}, L"b", L""));   // two unknown names aren't the same
CHECK(!BelongsTo(Note{.app = L"Some.App_1!App"}, L"D:\\x\\some.exe", L"Some App"));   // an app of its own: only its id counts
const Note site{.app = L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!https://example.org/"};
CHECK(BelongsTo(site, L"MSEdge", L"Browser") && BelongsTo(site, L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!App", L""));
CHECK(BelongsTo(Note{.app = L"Microsoft.MicrosoftEdge.Stable_8wekyb3d8bbwe!App"}, L"MSEdge", L"") && !BelongsTo(site, L"Else", L"example.org"));

// tile_turns_test.cpp
Turns t;
CHECK(t.Faces(0) == 1 && t.Faces(20) == 21 && (Turns{.each = 3}.Faces(20) == 8));
t.Next(2); CHECK(t.face == 1);
t.Next(2); t.Next(2); CHECK(t.face == 0);
t.Next(0); CHECK(t.face == 0);
t.face = 5; t.Arrived(1); CHECK(t.face == 1);
t.face = 5; t.Changed(3); CHECK(t.face == 0);
t.face = 2; t.Changed(3); CHECK(t.face == 2);

// start_layout_test.cpp: "liveOff":true is read and written as "newWindow" is, only when true; "live":{...} beside it stays as it is
```

- [ ] **Step 2:** Run, see them fail. **Step 3:** Build it (XML by `Windows.Data.Xml.Dom`). **Step 4:** All pass. Commit: `feat: what a notification says, and the turns of a tile`.

### Task 2: Reading, removing, opening

**Interfaces, produced** (`notifications.h`, UI thread only):

```cpp
inline constexpr UINT kNotesMessage = WM_APP + 14;   // NotesNow() has changed; never a second one before NotesNow
void WatchNotes(HWND app, bool on);                  // on: a look at once, then every second. Off: nothing
std::vector<Note> NotesNow();                        // newest first
void RemoveNotes(std::vector<uint32_t> ids);         // from Windows' list too; gone from NotesNow() at once
void OpenNote(Note note, std::wstring tileApp, HWND splash, WPARAM launch);   // not for Opens::App; as OpenBehindFlip's `open`
```

- A thread of its own, which also removes. The connection stays open while watching; `PRAGMA data_version` each second tells whether anything changed, and only then the list is read: `Type = 'toast'`, not expired, newest first, with the handler's `PrimaryId` and its rows of `NotificationData`. Busy: the old list stays until the next second. The display name is `DisplayName` in `HKEY_CLASSES_ROOT\AppUserModelId\<id>`, which has the user's and the machine's part, if `Apps()` doesn't have the id.
- One that is being removed is left out of every list until `RemoveNotification` has returned: a look that had begun before would bring it back. Removing also goes on after `WatchNotes(app, false)`: opening one closes Start.
- **The activator** is looked up once for each sender: `CustomActivator` in that registry key, else `System.AppUserModel.ToastActivatorCLSID` of the Start menu shortcut with its id (read from the `.lnk`), else `ToastActivatorCLSID` in its package's manifest (the package by the family name in the sender's id: Edge's entry in the Apps folder isn't its package's; then as `ManifestTileColor` in `apps.cpp`). Without one, `Activator` becomes `App` here, so a tap knows at once what it does.
- What is read must be what Notification Center shows: a test program compares the ids and the texts with the listener's, on this PC, and prints only counts.
- **Opening:** `AllowSetForegroundWindow(ASFW_ANY)` first, as `ShellOpen` does, while the tap still gives the right; the rest on a thread of its own. `Address`: `LaunchUriAsync`. `Activator`: the app's `INotificationActivationCallback`, with `CoAllowSetForegroundWindow`. A failure, or no answer after 5 s: `ShellOpen` starts `tileApp`, for the same `splash`. An app that has a window already gets 0.5 s for its activator: then, or after a failure, that window comes forward, as by a tap on its tile, and the app isn't started again (some programs that are running never answer). Nor is one that had no window at the tap but has one when it fails or the 5 s are over: it came up by itself, as from the tray, and is left alone. An activator that answers within 0.5 s may still have shown nothing: if the foreground is metro11's own then, the app's window comes forward, or if it has none 1.5 s after the tap either, the app starts.
- [ ] **Step 1:** Build it, with a small trial program that lists the notifications (made up from the same module) and opens the one that is tapped. All tests pass. Commit: `feat: Windows' notifications, read and opened`.
- [ ] **Step 2:** The user tries it with one notification of each app: did the right thing open? What doesn't work is decided before Task 4.

### Task 3: The tiles

- A tile's sprite has its colour; on it lie the faces, in a clip as large as the tile, and above them the name and the number, which don't move.
- **Faces:** as the mockup. Header: Segoe UI Light 26 DIP, one line, "..." at its end. Text: the tile name's font, 20 DIP a line, three lines (large: two for each). `TileTextColor` on the tile's colour. Only the face that is seen and the next are drawn.
- **Motion:** up by a tile's height, both faces together, 2000 ms, `cubic-bezier(0.1, 0.9, 0.2, 1)`, by the compositor. One timer of Start's asks each second which tiles are due; each began with an offset of its own.
- **The view is built anew** (`BuildView`: a resize, an app list): each tile keeps its face and its moment.
- The flip of a starting app takes the tile as it is seen. `Flip` in `splash.cpp` shows only the brush of its `face`, not what lies on it, so `InvokeTile` and `OpenBehindFlip` give it a flat drawing of the tile, made at the tap: the face it shows, name and number.
- Zoomed out, on All Apps, while a tile is dragged, a finger down on that tile, "Animation effects" off: it doesn't move on.
- [ ] **Step 1:** Build it. All tests pass. **Step 2:** Pictures from a harness with made-up notifications: each size, 0, 1, 3 and 20 of them, long and short, light and dark tiles, at each Start size; and with 188 tiles, 20 of them live, how long the timer and a face take (under 4 ms). Commit: `feat: Start's tiles show their apps' notifications`.

### Task 4: The menu

- `MenuItem` gets what a notification needs: a second line, a time, an X with its own action after which the menu stays open. The menu's log line never has a notification's text.
- The notifications are at the top, 56 DIP each, in a part that scrolls: by finger, wheel and touchpad, and along with Up and Down; Delete is the X. It is as high as the screen leaves it, and the items below are always there. Where they leave less than three rows (1280 x 720 DIP with Start at 120% or 140%), notifications and items scroll together instead. A drag scrolls and chooses nothing. The menu is 340 DIP wide then.
- A tap on one removes it (`RemoveNotes`) and opens it. `App`: as a tap on the tile, `void OpenTile(TileRef tile)` in `start.h`. Else `OpenBehindFlip` from the tile to its own app, with `OpenNote` as `open`: the splash covers Start, and goes as for any app that starts.
- Below them "Clear notifications" and "Turn live tile off" (or "on"), a line, then the items of today.
- One that arrives while the menu is open doesn't move it: it is there the next time.
- [ ] **Step 1:** Build it. All tests pass. **Step 2:** Pictures with 0, 1, 5 and 20 and with the tile switched off, landscape and portrait, on 1536 x 960 and 1280 x 720 DIP, at the three sizes. Commit: `feat: a tile's notifications in its menu`.
- [ ] **Step 3:** All four builds. A test version for the user, with a short list of what to try.

### Task 5: Wrap up

- [ ] The device checklist's rows; the user's findings fixed; a review of the whole plan; all four builds; a search for private names; ask before the push.
