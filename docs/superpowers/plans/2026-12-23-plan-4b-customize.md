# metro11 Plan 4b: Customizing Start

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** The user arranges Start by touch, mouse and keyboard:
- Tap-and-hold or right-click a tile: a small white menu at the tile with its size, "Always open a new window" and Unpin.
- Drag tiles to move them, also into a new group between two others.
- Pinch to a zoomed-out view of all groups; tap one to jump to it, drag one to move it; groups have names.
- Export and import the layout from the tray.
- Tapping the tile of an app that is already open flips it to a picture of the app's window.

**Architecture:** What Start shows moves out of `start.cpp` (760 lines) into a view with a small interface, so the new parts (menu, drag, zoom) sit in files of their own.
- Every change of the layout is a pure function in `metro11_core` with tests; one function in the app applies it, saves `start.json` and redraws.
- A drop goes where the tile would land nearest to the finger, found by trying each place with the existing `PlaceTiles`. So the preview and the result can't differ.

**Tech Stack:** as Plan 4a: C++20, MSVC, CMake presets and `scripts/build.ps1`, CTest with `tests/check.h`, C++/WinRT, Windows.UI.Composition, Direct2D/DirectWrite. New: a Win32 `EDIT` control for group names, `IFileSaveDialog` and `IFileOpenDialog`.

**Spec:** `docs/superpowers/specs/2026-12-05-metro11-design.md`, sections 9.1, 9.4, 9.5, 10, 11. Plan 4a built what this extends: `docs/superpowers/plans/2026-12-19-plan-4a-start-core.md`.

**How this plan is written:** pure logic comes with its complete tests and signatures. UI tasks give behaviour, values and interfaces; the design inside those limits is the implementer's, as in Plan 4a's Tasks 15-17.

## Decisions made before this plan

The user, 2026-12-23:
- **Tile commands** sit in a small white menu at the tile, for tap-and-hold and right-click alike [U]. No command bar, one tile at a time. A tap outside it only closes it and starts nothing [U, added while building].
- **"Always open a new window"** is a switch on each tile, in that menu [U]. It is off for every tile, File Explorer included: a tap goes to the open window, as in Windows 8.1 [U]. It replaces the tray's "Tiles always open a new window".
- **No one-time "Open new window"** item [U]. (Changed by the user on 2027-01-01: there is one, see spec 9.5.)
- **The design as a whole** [U: "sounds good"]: the menu, moving, the zoomed-out view, group names, export and import, and the small fixes below.
- **Order** [U]: this plan, then 4c (All Apps). Push to GitHub only after both.
- **The flip for an open app** [U, added while building]: the tile's back shows the last state of the app's window instead of the logo. It replaces "the flip only when an app starts". Where a picture is difficult, a minimized window say, the logo shows, as when an app starts.

Calls of this plan's own (each a [C] for the user to check on the device):
- **Hold** is 500 ms within 8 DIP. The menu opens while the finger is still down; moving 8 DIP from there closes it and lifts the tile.
- **The mouse** drags a tile after 4 DIP, without a hold.
- **A lifted tile** grows to 1.05, sits above everything and stays under the pointer where it was grabbed. The other tiles slide to their new places in 200 ms. A new place is taken at most every 120 ms, so tiles don't flutter.
- **During a drag every group keeps its left edge,** so what the finger is over doesn't slide away. Only a group that needs another column pushes the later ones right. The drop closes the gaps that are left.
- **Start scrolls** at 900 DIP/s while the pointer is within 60 DIP of the left or right edge during a drag.
- **A new group:** the pointer more than 20 DIP from every group: in the middle of the 80 DIP between two, or beyond the first or last one. A vertical bar in the accent colour shows it.
- **An empty group** disappears, with its name.
- **Zoomed out:** all groups fit the width, at most 0.4 of their size. The header stays; the "Start" title stays too.
- **The "-" button** sits at the bottom right, 40 DIP, 60% white, as Windows 8.1's.
- **A group's name box** is a small white window with Windows' own text field, so the touch keyboard and other languages work. Enter or a tap outside saves; Esc doesn't; an empty name removes it.
- **`start.json.bak`** is the layout as it was before the first change made with this plan's code, and is replaced by each import.
- **Export and import** are greyed out while the mode is off: the layout is only loaded with the mode, so an export would write an empty one.
- **The picture for the flip** is taken at the tap and never stored: kept in memory until the splash is gone. A throwaway test (2026-12-23, 1920x1200, Windows.Graphics.Capture): a covered window's picture takes 71-127 ms, and the card's back shows from 175 ms on; a protected or minimized window gives none; a minimized one gives its current content 80-120 ms after it is restored, sometimes with a blank first frame.
- **Left out:** selecting several tiles, uninstalling, "Run as administrator" (Start never starts anything elevated), arrow keys in the zoomed-out view.

## Global Constraints

- Windows 11 24H2 and newer; ARM64 and x64 builds. Runs as a normal user, never elevated, no `uiAccess`, no network. One instance. Per-monitor DPI aware (v2).
- "The UI thread never waits on the shell, another app's window or the network while Start is open. Its only disk work is our own small files." So file dialogs run on a worker thread.
- "Anything that follows a finger is at most one frame behind the latest touch position." "No dropped frames."
- "Taps launch what they show": a tap that became a hold, a drag, a pan or a pinch never launches.
- `start.json`: an unreadable file is never saved over; a broken one is set aside as `.bad`; per-tile `live` data round-trips; unknown keys are ignored. Tiles of apps that aren't installed stay in the file, hidden, at their place among their neighbours.
- Units: the grid's DIPs, Start's DIPs, pointer positions (`Layer::ToDip`) and the tracker's position agree at 100%, 120% and 140%; text sits on whole pixels at rest.
- "An old animation never touches a newer opening." "No stale overlays."
- Every way to close Start still works in the middle of a hold, a drag, a pinch or with the name box open, and leaves the layout either unchanged or fully changed.
- The build prints no `warning C`; every test passes.

## Review Focus

1. **The layout never loses a tile.** Every edit is one of `layout_edit`'s functions; hidden tiles keep their place; a crash in mid-drag leaves the old file.
2. **One pointer, one meaning.** Trace tap, hold, hold-and-drag, pan, mouse drag, right-click, second finger and pinch, each also interrupted by a cancel, a rebuild (`Build`) and a close.
3. **The preview is the result.** The tile lands where `FindDrop` puts it for the place where the pointer lifted, in the order the tiles then show; only the gaps close.
4. **Closing in any state**, as the constraint says.
5. **No regressions** in launching, the flip, scrolling, the keyboard and the splash.

## File Structure

```
src/core/                         metro11_core: pure logic, CTest tests beside it
  layout_edit.h/.cpp (+_test)     resize, unpin, move a tile or a group, new group, rename
  drop_target.h/.cpp (+_test)     where a dragged tile lands
  zoom_layout.h/.cpp (+_test)     the zoomed-out view: scale, a pinch's progress
src/app/
  start_view.h/.cpp               what Start shows: build, tiles, groups, buttons, scrolling, hit tests (out of start.cpp)
  start_background.h/.cpp         the colour or the wallpaper behind it (out of start.cpp)
  start_tip.h/.cpp                the corner tip (out of start.cpp)
  start_edit.h/.cpp               the tile menu, dragging a tile, applying and saving a change
  start_zoom.h/.cpp               the zoomed-out view, pinch, dragging a group
  name_box.h/.cpp                 the small window that asks for a group's name
  layout_files.h/.cpp             export and import, on a worker thread
  window_picture.h/.cpp           a picture of an app's window, on a worker thread
  start.cpp                       opening and closing, the keyboard, which pointer means what
```

The build and test command, in every task: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`. It must end with `100% tests passed` and print no `warning C`.

---
### Task 1: Split start.cpp

**Files:** create `start_view.h/.cpp`, `start_background.h/.cpp`, `start_tip.h/.cpp`; modify `start.cpp`, `start.h`, `corners.cpp`, `app.cpp`, `src/app/CMakeLists.txt` (all in `src/app`).

A move, with no change in behaviour. The interface other tasks use:

```cpp
// start_view.h: what Start shows. UI thread only. DIPs are Start's, from the monitor's top-left.
struct TileView {
    TileRef ref;                    // its place in the layout (hidden tiles have no TileView)
    std::wstring app;
    D2D1_RECT_F rect;               // with the tiles scrolled to the start
    ui::wuc::SpriteVisual visual{nullptr};
};
struct GroupView {
    size_t group;                   // its index in the layout
    D2D1_RECT_F rect;               // its tiles' area
    ui::wuc::ContainerVisual visual{nullptr};
};
const std::vector<TileView>& TileViews();
const std::vector<GroupView>& GroupViews();
int TileAt(D2D1_POINT_2F p);        // -1: none; counts the scrolling
float ScrollPosition();
void ScrollTo(float position);      // at once
void ScrollBy(float velocity);      // DIP/s, with inertia
```

`TileRef` is `struct TileRef { size_t group = 0, tile = 0; };` and lives in `src/core/start_layout.h` from this task on.

- [ ] **Step 1:** Move the code. `start.cpp` keeps `OpenStart`, `CloseStart`, `Leave`, `StartMessage`, the press handling, the keyboard and `InvokeTile`. No file includes another's private state: what is shared goes through the headers.
- [ ] **Step 2:** Build; all tests pass. `git diff --stat` shows moved lines, and no function's body changed except for the calls into the new headers. List every exception in the report.
- [ ] **Step 3:** Commit: `refactor: Start's view, background and corner tip in files of their own`

### Task 2: Small fixes from plans 3 and 4a

**Files:** `src/core/settings.cpp`, `src/core/settings.h`, `src/core/settings_test.cpp`, `src/app/charms.cpp`, `src/app/pane.cpp`, `src/app/app.cpp`, `src/app/start.cpp`.

- `LoadSettings`: when a broken file can't be moved to `.bad`, return `unreadable = true`, as `LoadLayout` does. Test it the way `start_layout_test.cpp` does, with the file held open.
- The charms bar and the pane: only an uncancelled first-button press and release of one pointer invokes an item.
- The mouse's hint counts as "not showing": a touch swipe and Win+C open the bar over it.
- `CloseBar(false)` during the closing animation hides the bar at once. `CloseStart(false)` does the same for Start.
- `TaskbarCreated` also arrives when the primary display's DPI changes: Start closes only if `Shell_TrayWnd`'s window handle has changed. Otherwise it is laid out again.

- [ ] **Step 1:** The settings test fails; then the fix; it passes.
- [ ] **Step 2:** The other fixes. Build; all tests pass.
- [ ] **Step 3:** Commit: `fix: small charms, settings and display-scale leftovers`

### Task 3: The per-tile switch and the layout's edits

**Files:** create `src/core/layout_edit.h`, `layout_edit.cpp`, `layout_edit_test.cpp`; modify `src/core/start_layout.h`, `start_layout.cpp`, `start_layout_test.cpp`, `src/core/CMakeLists.txt`.

`Tile` gains `bool newWindow = false;   // a tap always opens a new window [U]`. In `start.json` it is `"newWindow":true`, written only when true; a value that isn't a boolean counts as false.

```cpp
// layout_edit.h: changes to Start's layout. A reference that isn't there changes nothing.
void ResizeTile(StartLayout& l, TileRef t, TileSize size);
void UnpinTile(StartLayout& l, TileRef t);                       // a group left empty goes too
// To just before `before` (its tile == that group's count: the end), both numbered as before the move. Returns where
// the tile is now.
TileRef MoveTile(StartLayout& l, TileRef from, TileRef before);
// Into a new, unnamed group just before group `before` (== the group count: last). A tile alone in its group, dropped
// beside that group, changes nothing.
TileRef MoveTileToNewGroup(StartLayout& l, TileRef from, size_t before);
void MoveGroup(StartLayout& l, size_t from, size_t before);      // numbered as before the move
void RenameGroup(StartLayout& l, size_t group, std::wstring name);   // trimmed; at most 64 characters
```

- [ ] **Step 1:** Write the failing test, `src/core/layout_edit_test.cpp`:

```cpp
#include "layout_edit.h"
#include "check.h"

namespace {
StartLayout Two() {   // A: a b c; B: d
    StartLayout l;
    l.groups.push_back({L"A", {{L"a"}, {L"b"}, {L"c"}}});
    l.groups.push_back({L"B", {{L"d"}}});
    return l;
}
std::wstring Text(const StartLayout& l) {   // "A:abc B:d"
    std::wstring s;
    for (const TileGroup& g : l.groups) {
        if (!s.empty()) s += L' ';
        s += g.name + L":";
        for (const Tile& t : g.tiles) s += t.app;
    }
    return s;
}
bool At(TileRef r, size_t group, size_t tile) { return r.group == group && r.tile == tile; }
}   // namespace

int main() {
    StartLayout l = Two();
    CHECK(At(MoveTile(l, {0, 0}, {0, 2}), 0, 1) && Text(l) == L"A:bac B:d");
    l = Two();
    CHECK(At(MoveTile(l, {0, 0}, {0, 3}), 0, 2) && Text(l) == L"A:bca B:d");
    l = Two();
    CHECK(At(MoveTile(l, {0, 1}, {0, 1}), 0, 1) && Text(l) == L"A:abc B:d");   // its own place
    l = Two();
    CHECK(At(MoveTile(l, {0, 1}, {1, 0}), 1, 0) && Text(l) == L"A:ac B:bd");
    l = Two();
    CHECK(At(MoveTile(l, {1, 0}, {0, 0}), 0, 0) && Text(l) == L"A:dabc");      // the emptied group goes
    l = Two();
    MoveGroup(l, 1, 0);
    CHECK(Text(l) == L"B:d A:abc");
    CHECK(At(MoveTile(l, {0, 0}, {1, 3}), 0, 3) && Text(l) == L"A:abcd");      // ... and the later ones move up

    l = Two();
    CHECK(At(MoveTileToNewGroup(l, {0, 1}, 1), 1, 0) && Text(l) == L"A:ac :b B:d");
    l = Two();
    CHECK(At(MoveTileToNewGroup(l, {0, 1}, 2), 2, 0) && Text(l) == L"A:ac B:d :b");
    l = Two();
    CHECK(At(MoveTileToNewGroup(l, {1, 0}, 0), 0, 0) && Text(l) == L":d A:abc");
    l = Two();
    CHECK(At(MoveTileToNewGroup(l, {1, 0}, 1), 1, 0) && Text(l) == L"A:abc B:d");   // alone, dropped beside itself
    CHECK(At(MoveTileToNewGroup(l, {1, 0}, 2), 1, 0) && Text(l) == L"A:abc B:d");

    l = Two();
    UnpinTile(l, {0, 1});
    CHECK(Text(l) == L"A:ac B:d");
    UnpinTile(l, {1, 0});
    CHECK(Text(l) == L"A:ac");
    ResizeTile(l, {0, 1}, TileSize::Large);
    CHECK(l.groups[0].tiles[1].size == TileSize::Large);
    RenameGroup(l, 0, L"  Work \t");
    CHECK(l.groups[0].name == L"Work");
    RenameGroup(l, 0, std::wstring(100, L'x'));
    CHECK(l.groups[0].name.size() == 64);

    const StartLayout before = l;   // what isn't there changes nothing
    UnpinTile(l, {5, 0});
    ResizeTile(l, {0, 9}, TileSize::Small);
    MoveTile(l, {0, 0}, {7, 0});
    MoveTile(l, {3, 0}, {0, 0});
    MoveTileToNewGroup(l, {0, 9}, 0);
    MoveGroup(l, 4, 0);
    RenameGroup(l, 4, L"no");
    CHECK(l == before);
}
```

Add to `start_layout_test.cpp`: a tile with `newWindow` round-trips; `LayoutToJson` of one without it has no `newWindow` in its text; `"newWindow":"yes"` reads as false.

- [ ] **Step 2:** Run the build; it fails on the missing header.
- [ ] **Step 3:** Write it. All tests pass (18).
- [ ] **Step 4:** Commit: `feat: edits of the Start layout, and a tile's own new-window switch`

### Task 4: The tile menu

**Files:** create `src/app/start_edit.h`, `start_edit.cpp`; modify `src/app/menu.h`, `menu.cpp`, `start.cpp`, `start_view.*`, `look.h`, `motion.h`, `app.cpp`, `src/core/settings.*`, `settings_test.cpp`, `src/app/CMakeLists.txt`.

**The menu module** gets `bool checked = false;` (a tick before the name; every name in a menu with a tick lines up) and `bool line = false;` (a thin line above the item) in `MenuItem`. It is as wide as its longest name needs, at least 180 DIP. It sits below its anchor, or above when there is no room, and is always fully on screen.

The tile menu is the first menu whose items leave Start open. Today `Choose` hides the menu while it has the foreground; Windows then activates another window, and if that is an app, `StartForeground` closes Start. So choosing an item, and lifting a tile out of its menu (Task 6), give the foreground back to the menu's `owner` before the menu hides.

**A tile's menu:** Small, Medium, Wide, Large (the current one ticked); line; Always open a new window (ticked when on; not on the Desktop tile); line; Unpin from Start.

**Opening it:**
- Touch and pen: 500 ms down within 8 DIP. It opens while the finger is down; lifting leaves it open and launches nothing.
- Mouse: the right button's release on the tile it went down on.
- Keyboard: the Menu key or Shift+F10 on the framed tile.
- Turn off Windows' own press-and-hold feedback for Start's window (`SetWindowFeedbackSetting`, `FEEDBACK_TOUCH_PRESSANDHOLD` and `FEEDBACK_PEN_PRESSANDHOLD`).
- A hold on coasting tiles, on empty space or on a button does nothing. A pan that has begun cancels the hold.

**Applying a change:** one function, `void ChangeLayout(const std::function<void(StartLayout&)>& change)` in `start_edit.h`:
- It changes the layout in memory, saves it (not when the file was unreadable: log that) and redraws Start where it is scrolled.
- Before the very first save it copies `start.json` to `start.json.bak`, if that file doesn't exist.
- Tiles slide in 200 ms from where they were shown to their new places. They are matched by app (an app's second tile with its second), not by group: a group that comes or goes renumbers the later ones.
- The keyboard's frame stays on its tile.

**The tray toggle goes:** remove the menu item, its command, `Settings::tilesOpenNewWindow`, its JSON key and its test lines (an old key in the file is ignored). `InvokeTile` uses the tile's own `newWindow`.

- [ ] **Step 1:** The menu module, then the tile menu, then the removal. Build; all tests pass.
- [ ] **Step 2:** Commit: `feat: a tile's menu: size, always a new window, unpin`
- [ ] **Step 3:** Device check with the user: hold, right-click and the Menu key; each size; the switch on File Explorer, on and off; Unpin; the menu near each screen edge and at 140%; a hold that turns into a pan; Start stays open after each choice; the pane's and Start's own Power menus look as before. Afterwards put `start.json.bak` back: nothing can pin a tile again before Plan 4c.

### Task 5: Where a dragged tile lands

**Files:** create `src/core/drop_target.h`, `drop_target.cpp`, `drop_target_test.cpp`; modify `src/core/CMakeLists.txt`.

```cpp
// drop_target.h
struct Drop {
    bool newGroup = false;
    TileRef before;      // MoveTile's `before`; for a new group, before.group is MoveTileToNewGroup's
    bool operator==(const Drop&) const = default;
};
// Where the tile `dragged` goes with the pointer at pointerX and the tile's centre at (x, y), DIPs from the tile area's
// top-left. `groups` are the shown ones as the drag began, none empty; where they were then is what counts, whatever the
// preview has moved since. The pointer picks the group: more than 20 DIP from the nearest one it is a new group, on that
// side of it. Else the place in that group where the tile would land closest to (x, y), found by placing the group with
// the tile in each place, from the group's left edge; of equally close places the earliest. Its own place wins a tie and
// is {false, dragged}.
Drop FindDrop(const std::vector<std::vector<TileSize>>& groups, TileRef dragged, int rows, float pointerX, float x, float y);
```

- [ ] **Step 1:** Write the failing test (the cases were run against a prototype, with MSVC too):

```cpp
#include "drop_target.h"
#include "check.h"

int main() {
    using enum TileSize;
    // four mediums, two rows: (0,0) (160,0) (0,160) (160,160), each 150 square; held at the centre
    const std::vector<std::vector<TileSize>> four = {{Medium, Medium, Medium, Medium}};
    CHECK(FindDrop(four, {0, 0}, 2, 75, 75, 75) == (Drop{false, {0, 0}}));       // where it is
    CHECK(FindDrop(four, {0, 0}, 2, 235, 235, 235) == (Drop{false, {0, 4}}));    // the last place
    CHECK(FindDrop(four, {0, 0}, 2, 235, 235, 75) == (Drop{false, {0, 2}}));     // the second place
    CHECK(FindDrop(four, {0, 3}, 2, 75, 75, 75) == (Drop{false, {0, 0}}));       // the first
    CHECK(FindDrop(four, {0, 3}, 2, 200, 200, 260) == (Drop{false, {0, 3}}));    // near its own: stays

    // two groups: 0-310 and 390-540
    const std::vector<std::vector<TileSize>> two = {{Medium, Medium}, {Medium}};
    CHECK(FindDrop(two, {0, 0}, 4, 350, 350, 75) == (Drop{true, {1, 0}}));       // between them
    CHECK(FindDrop(two, {0, 0}, 4, 325, 325, 75) == (Drop{false, {0, 2}}));      // 15 DIP off the first: still in it
    CHECK(FindDrop(two, {0, 0}, 4, 375, 375, 75) == (Drop{false, {1, 0}}));      // 15 DIP off the second
    CHECK(FindDrop(two, {0, 0}, 4, 600, 600, 75) == (Drop{true, {2, 0}}));       // after the last
    CHECK(FindDrop(two, {1, 0}, 4, -40, -40, 75) == (Drop{true, {0, 0}}));       // before the first
    CHECK(FindDrop(two, {0, 0}, 4, 465, 465, 75) == (Drop{false, {1, 0}}));      // onto the other group's tile
    CHECK(FindDrop(two, {1, 0}, 4, 75, 75, 400) == (Drop{false, {0, 2}}));       // below the first group's tiles: its end

    // the pointer, not the tile's centre, picks the group: a wide tile held by its left end
    CHECK(FindDrop({{Medium}, {Wide}}, {1, 0}, 4, -30, 120, 75) == (Drop{true, {0, 0}}));
    // the end of a full column is the top of a new one, reached from just beside the group
    const std::vector<std::vector<TileSize>> full = {{Medium, Medium, Medium, Medium}, {Medium}};
    CHECK(FindDrop(full, {1, 0}, 2, 325, 325, 75) == (Drop{false, {0, 4}}));

    // a wide tile among mediums lands on even places only, and a small one shares a medium's place
    const std::vector<std::vector<TileSize>> mixed = {{Wide, Medium, Small, Small}};
    CHECK(FindDrop(mixed, {0, 0}, 4, 155, 155, 235) == (Drop{false, {0, 2}}));   // under the medium; the end is as close, but later
    CHECK(FindDrop(mixed, {0, 3}, 4, 35, 35, 195) == (Drop{false, {0, 1}}));     // under the wide one, before the medium

    CHECK(FindDrop({{Medium}}, {0, 0}, 4, 75, 75, 75) == (Drop{false, {0, 0}}));   // the only tile
}
```

If a case turns out to contradict the rule in the header when traced by hand, stop and report it: the rule wins, and the controller corrects the case.

- [ ] **Step 2:** The build fails on the missing header; then write it; all tests pass (19).
- [ ] **Step 3:** Commit: `feat: where a dragged tile lands`

### Task 6: Dragging a tile

**Files:** modify `src/app/start_edit.h`, `start_edit.cpp`, `start.cpp`, `start_view.*`, `look.h`, `motion.h`.

- It begins 8 DIP after a hold (the menu closes), or 4 DIP after a left mouse press on a tile. From then on that pointer launches nothing.
- The tile lifts (1.05, above everything), follows the pointer and leaves its place open. `FindDrop` picks the place, from the pointer and the lifted tile's centre, both counting the scrolling; the other tiles slide there in 200 ms; for a new group the bar shows instead, in the gap the pointer is in. Places change at most every 120 ms, and once more when the pointer lifts.
- The preview places each group by itself, from the left edge it had when the drag began, as `FindDrop` measures; a group that grows pushes the later ones right. Placing the whole result at once instead would move groups up to 390 DIP away from the finger that chose them.
- Within 60 DIP of the left or right edge Start scrolls at 900 DIP/s, also when the pointer rests; the place follows.
- Lifting: the tile settles into its place in 150 ms and the change is saved through `ChangeLayout`. If nothing changed, nothing is saved.
- Esc, a cancelled pointer, a rebuild, Start closing in any way: the tile goes back and nothing is saved.
- Hidden tiles: `FindDrop` works on the shown ones. It gets only groups with a shown tile. Its answer turns into a layout position just before the shown tile or group it names, or at the end of the group or the layout.
- A second finger is ignored during a drag.

- [ ] **Step 1:** Build it. All tests pass.
- [ ] **Step 2:** Commit: `feat: tiles move by touch and mouse, also into new groups`
- [ ] **Step 3:** Device check with the user: drag by finger, pen and mouse; across groups; into a new group; along the screen's edge with more groups than fit; Esc in mid-drag; the Start charm and Alt+Tab in mid-drag; a flick still scrolls and a tap still launches.

### Task 7: The zoomed-out view

**Files:** create `src/core/zoom_layout.h`, `zoom_layout.cpp`, `zoom_layout_test.cpp`, `src/app/start_zoom.h`, `start_zoom.cpp`; modify `start.cpp`, `start_view.*`, `look.h`, `motion.h`, both `CMakeLists.txt`.

```cpp
// zoom_layout.h
struct ZoomView {
    float scale = 1, left = 0, top = 0;   // a point (x, y) of the tile area shows at (left + x * scale, top + y * scale)
};
ZoomView ZoomOut(float gridWidth, float gridHeight, float screenWidth, float screenHeight);   // 120 DIP margins; 0.1-0.4
// How far a pinch has come from one view to the other, 0-1, for the fingers' distance over its distance at the start.
float PinchOut(float ratio);   // 0 at 1, 1 at 0.6 and below
float PinchIn(float ratio);    // 0 at 1, 1 at 1.6 and above
```

- [ ] **Step 1:** Write the failing test:

```cpp
#include <cmath>
#include "zoom_layout.h"
#include "check.h"

namespace {
bool Near(float a, float b) { return std::abs(a - b) < 0.01f; }
}

int main() {
    ZoomView v = ZoomOut(6480, 630, 1536, 960);   // (1536 - 240) / 6480
    CHECK(Near(v.scale, 0.2f) && Near(v.left, 120) && Near(v.top, (960 - 630 * 0.2f) / 2));
    v = ZoomOut(700, 630, 1536, 960);             // few tiles: never bigger than 0.4
    CHECK(Near(v.scale, 0.4f) && Near(v.left, 120));
    v = ZoomOut(100000, 630, 1536, 960);          // very many: never smaller than 0.1
    CHECK(Near(v.scale, 0.1f));
    CHECK(Near(ZoomOut(0, 630, 1536, 960).scale, 0.4f));   // no tiles
    CHECK(PinchOut(1) == 0 && PinchOut(1.5f) == 0 && Near(PinchOut(0.8f), 0.5f) && Near(PinchOut(0.6f), 1) && PinchOut(0.1f) == 1);
    CHECK(PinchIn(1) == 0 && PinchIn(0.5f) == 0 && Near(PinchIn(1.3f), 0.5f) && Near(PinchIn(1.6f), 1) && PinchIn(9) == 1);
}
```

- [ ] **Step 2:** It fails; write it; all tests pass (20). Commit: `feat: the zoomed-out view's geometry`
- [ ] **Step 3:** The view:
  - **Out:** a two-finger pinch that follows the fingers and settles by where it was let go (half way decides), Ctrl + wheel down, Ctrl + minus, or the "-" button. **In:** a spread, Ctrl + wheel up, Ctrl + plus, Esc, or a tap on a group, which scrolls to that group.
  - The tiles scale as one picture in the compositor, 300 ms on the main curve when no finger leads. Names stay readable: zoomed out, each group's name is drawn again at 20 DIP above it, an unnamed group shows none.
  - Zoomed out, a tile can't be tapped, held or dragged by itself: the whole group is what the pointer meets. Esc goes back to the normal view first; a second Esc closes Start.
  - A second finger turns a press, a hold or a pan into a pinch; it ends when either finger lifts, and the other one then does nothing until it lifts too.
  - Opening Start always shows the normal view. A rebuild (`Build` sets the stage's scale to 1 today) keeps the view it finds: moving or naming a group saves through `ChangeLayout`, and Start stays zoomed out. A rebuild in mid-pinch ends the pinch.
  - Zooming out drops the keyboard's frame, so Enter can't launch a tile there.
- [ ] **Step 4:** Build. Commit: `feat: the zoomed-out view of all groups`

### Task 8: Moving and naming groups

**Files:** create `src/app/name_box.h`, `name_box.cpp`; modify `src/app/start_zoom.*`, `start_edit.*`, `start.cpp`, `start_view.*`, `pane.*`, `look.h`, `src/app/CMakeLists.txt`.

- Zoomed out, a group is dragged like a tile (hold then move, or the mouse): the others make room, and it is saved with `MoveGroup`. It goes before the first other shown group whose centre, as the drag began, is right of the dragged group's centre; if there is none, to the end.
- A hold or right-click on a group (zoomed out), or on its name or the empty line where a name would be (normal view): a menu with one item, "Name group".
- `void AskName(HMONITOR monitor, float size, D2D1_RECT_F anchor, const std::wstring& current, HWND owner, std::function<void(const std::wstring&)> done);` A white box, 280 DIP wide, with a Win32 `EDIT` filled with the current name and all of it selected, at most 64 characters. Enter or a tap elsewhere saves through `RenameGroup`; Esc closes it without saving. It counts as one of our own windows, so Start stays open beneath it.
- Every way to close Start closes the box without saving.
- Windows' own input windows (touch keyboard, emoji panel, input switcher: `TextInputHost.exe`, in `pane.cpp`'s `IsWindowsPanel`) close neither the box nor Start if they take the foreground. `StartForeground` would close Start today. Whether they do take it is untested: watch for it in the device check.

- [ ] **Step 1:** Build it. All tests pass. Commit: `feat: groups move and have names`
- [ ] **Step 2:** Device check with the user, for Tasks 7 and 8: pinch slowly and quickly; Ctrl + wheel; the "-" button; tap a group; drag groups; name one by touch keyboard and by hardware keyboard, with the user's other input language too; an empty name; Esc at each step.

### Task 9: Export and import

**Files:** create `src/app/layout_files.h`, `layout_files.cpp`; modify `src/app/app.cpp`, `start.*`, `start_edit.*`, `ui.h`, `ui.cpp`, `maximizer.cpp`, `src/app/CMakeLists.txt`.

- The tray menu gets "Export Start layout..." and "Import Start layout..." after "Start size", greyed out while the mode is off (`!g_modeApplied`).
- The dialogs run on a worker thread (STA). The default name is `metro11 Start layout.json`. The worker reads or writes the file and posts the result; the UI thread applies it. An exception on the worker (a huge file, say) counts as a failure. One dialog at a time.
- The dialogs are windows of our process, but for the rest of metro11 they must count as another app's. Otherwise Start, opened over one, can stay in front of it, and forced maximize skips it, against spec 9.8 (all file pickers are maximized [U]). So `ui::IsOurs` compares the window's thread with the UI thread, not the process, and the maximizer uses it for `ours` and drops `WINEVENT_SKIPOWNPROCESS`.
- Import: text that `LayoutFromJson` refuses, or a layout without a single tile, changes nothing, and a tray notice says so. So does a `start.json` that was unreadable at the start or can't be copied now. Otherwise `start.json` is copied to `start.json.bak`, the new layout is saved, and Start is redrawn if it is open. Then `RefreshApps` with the new layout's apps: icons are only loaded for pinned ones. An import also ends a first run still waiting for the app list, whose pins would replace it.
- Export writes `LayoutToJson`'s text. A failure shows a tray notice.

- [ ] **Step 1:** Build it. All tests pass. Commit: `feat: export and import the Start layout`

### Task 10: The flip to an open app's picture

**Files:** create `src/app/window_picture.h`, `window_picture.cpp`; modify `src/app/splash.h`, `splash.cpp`, `launch.h`, `launch.cpp`, `start.cpp`, `look.h`, `motion.h`, `src/app/CMakeLists.txt`.

- Tapping a tile whose app has a window to switch to opens the same splash as starting an app: the tile turns over while it grows. Nothing is launched; `SwitchTo` restores the window and brings it forward under the splash. A tile with "Always open a new window", an app without a window, and the Desktop tile stay as they are.
- `window_picture.h`: `void TakePicture(HWND window, HWND notify, WPARAM id);` and a way to fetch the result, as `images.h` and the wallpaper do it. Everything runs on a worker thread, with Windows.Graphics.Capture (`IGraphicsCaptureItemInterop::CreateForWindow`), without the cursor and the border (`IsCursorCaptureEnabled`, `IsBorderRequired` false). The result is `Pixels`, posted to the splash.
  - An open window: its first frame.
  - A minimized one: wait until it is restored, then the newest frame 60 ms after the first one, which can be blank.
  - No picture: a protected window (`GetWindowDisplayAffinity` isn't `WDA_NONE`), capture not supported, any failure, or nothing within 400 ms of the tap.
- The card's back starts as today, the colour with the app's icon. The picture covers it when it arrives, in the place the window has on the monitor (its frame without the invisible borders), at the monitor's pixels, so the fade at the end shows no jump. If the back is already showing (175 ms on), it fades in over 100 ms. If it comes after the flip has ended, it is dropped.
- The splash ends by the same rules (`launch_wait.h`): for an open window that is right after the flip, once the window is in front. The window being switched to counts as the app's window from the start. If Windows refuses to bring it forward, the splash closes after the flip, and the log says why, as today.
- Closing, Esc, a tap, the charms over the splash and a new tap behave as with a starting app. A picture that arrives for an older splash is dropped. The pixels are freed when the splash has gone.

- [ ] **Step 1:** Build it. All tests pass. The log says how long each picture took, and why one is missing.
- [ ] **Step 2:** Commit: `feat: an open app's tile flips to a picture of its window`

### Task 11: Checklist and device session

**Files:** `docs/checklists/robustness.md`

- [ ] **Step 1:** Add a section `## Customizing Start (plan 4b)` with these rows:

| # | Do | Expect |
| --- | --- | --- |
| E1 | Hold a tile, right-click a tile, Menu key on a framed tile | The same menu at the tile, fully on screen at 100%, 120% and 140%. Nothing launches. |
| E2 | Each size on a medium tile, then restart metro11 | It takes the size, the others slide; the size stays after the restart. |
| E3 | "Always open a new window" on File Explorer: on, tap twice; off, tap | Two windows; then the open one comes forward. Other tiles aren't affected. |
| E4 | Unpin a tile; unpin a group's last tile | It goes; the empty group goes with it. |
| E5 | Drag a tile: within a group, to another, between two groups, past the last; by finger and mouse | What is under the finger stays there during the drag; it lands where it showed and the gaps close; between groups a new one appears; saved after a restart. |
| E6 | Drag to the screen's edge with more groups than fit | Start scrolls; the drop lands there. |
| E7 | In mid-drag: Esc; Start charm; Alt+Tab; rotate the screen | The tile is back at its old place; `start.json` is unchanged. |
| E8 | Pinch, Ctrl + wheel, the "-" button; tap a group; Esc | Follows the fingers; the group comes into view; Esc zooms in, the next one closes Start. |
| E9 | Zoomed out: drag a group; hold it > Name group | It moves; the name shows in both views. |
| E10 | Export, unpin a few tiles, import | The file windows open maximized. The layout is back, icons included, without a second of blank tiles; `start.json.bak` holds the one before the import. |
| E11 | Import a text file that isn't a layout | A notice; nothing changes. |
| E12 | A tile of an uninstalled app between two others; move its neighbours; reinstall the app | Its tile is back among the same neighbours. |
| E13 | Suspend the app process in mid-drag | The watchdog clears it in about 3 s; `start.json` is whole. |
| E14 | Tray > Import, then open Start over the file window, then Alt+Tab to it; exit the mode and open the tray menu | Start closes and the file window is usable. Export and Import are grey with the mode off. |
| E15 | Tap the tile of an open app: Edge, File Explorer, a Store app; once more after the Desktop tile (all minimized) | The tile flips to the app's window as it is, and nothing jumps when the flip ends. No yellow border. After the Desktop tile: the window, or the logo if the picture came too late. |
| E16 | Tap the tiles of two open apps in quick succession; Esc and Win+C in mid-flip; an app that isn't running | The last one wins; Esc and the charms work as when an app starts; a starting app still flips to its logo. |

- [ ] **Step 2:** Export the user's layout first, and import it again at the end (nothing can pin a tile before Plan 4c). Run the rows with the user, fill in the results, and commit: `docs: record the plan 4b device session results`

---

## Self-review notes (writer's check against the spec)

- **9.5 "Customize":** menu Task 4, moving Tasks 5-6, new group Tasks 5-6, group names Task 8.
- **9.5 "Pinch":** Task 7.
- **9.5 "Layout file ... exported and imported":** Task 9.
- **9.5 "Tap a tile" with the tile's own switch:** Tasks 3-4; the flip to an open app's picture: Task 10.
- **Plan 3's parked charms fixes and Plan 4a's leftovers:** Task 2. Not taken: a second tap within 290 ms of launching (the flip covers it now), blank tiles for about 1 s after a failed first listing at sign-in, a hand-edited `startScale`, moving the arrow keys' nearest-tile choice to core, and the Personalize page's 612 DIP height.
- **Test counts:** 17 today; 18 after Task 3, 19 after Task 5, 20 after Task 7.
