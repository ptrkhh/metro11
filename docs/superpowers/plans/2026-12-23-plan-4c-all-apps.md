# metro11 Plan 4c: All Apps

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Every installed app is one swipe away from Start:
- Swipe up on Start, or tap the down arrow: a page with all apps, A to Z, or by install date.
- Tap an app to open it, as its tile would. Hold or right-click it: pin it to Start, uninstall it, open its file location, run it as administrator.
- Newly installed apps are marked "NEW", and Start says how many there are.
- Pinch the page for a list of letters to jump to.
- Typing on Start opens Windows Search with what was typed.

**Architecture:** All Apps is a second page in Start's own window. It has its own view and scroll; one number, 0 (Start) to 1 (All Apps), moves both pages in the compositor, as the zoom does it today.
- What is sorted where, which apps are new, and what pinning does to the layout are pure functions in `metro11_core` with tests.
- The page is built in small steps after Start has opened, and kept until something changes, so a swipe finds it ready.

**Tech Stack:** as Plan 4b. Nothing new to install.

**Spec:** `docs/superpowers/specs/2026-12-05-metro11-design.md`, sections 9.5, 10, 11. Plans 4a and 4b built what this extends: `docs/superpowers/plans/2026-12-19-plan-4a-start-core.md`, `docs/superpowers/plans/2026-12-23-plan-4b-customize.md`.

**How this plan is written:** as Plan 4b. Pure logic comes with its tests and signatures. UI tasks give behaviour, values and interfaces; the design inside those limits is the implementer's.
- **Left out:** sorting by most used and by category; pinning to the taskbar; choosing several apps at once; opening Start directly on All Apps.

## Decisions made before this plan

The user, 2026-12-23:
- **"NEW" label and a line on Start** [U]: "2 new apps installed" at the bottom left, by the down arrow, as in Windows 8.1. The line goes when those apps have been opened.
- **An app's menu** [U]: Pin to Start (or Unpin from Start) and Uninstall; for desktop apps also Open file location and Run as administrator. "Run as administrator" is the one place where metro11 starts something elevated: Windows asks first, and metro11 itself never runs elevated.
- **Push to GitHub** after this plan and Plan 4b [U], after a last yes.

With the user's yes to this plan, it is committed together with these changes of the spec (`docs: plan 4c, All Apps`):
- Section 5, "Launching apps as administrator", gets: "One exception: "Run as administrator" in an app's menu in All Apps, where Windows asks first [U, 2026-12-23]."
- Section 9.5, All Apps: "Press-and-hold an app to pin it to Start. Newly installed apps get a "NEW" badge." becomes "Press-and-hold or right-click an app for its menu: Pin to Start or Unpin from Start, Uninstall, and for desktop apps Open file location and Run as administrator. Newly installed apps are marked "NEW", and Start says how many there are at the bottom left [U, 2026-12-23]."

Measured on the user's PC, 2026-12-23 (186 apps):
- `Package.InstalledDate` is "installed or last updated" (Microsoft's words), and was later than the real installation for 46 of 58 packages. The creation date of the package's data folder (`%LOCALAPPDATA%\Packages\<family name>`) exists for all 58.
- A desktop app's date is the creation date of its shortcut in one of the two Start menu folders, matched by the name Windows displays: 126 of 126, in 0.8 s. The list itself, read at every opening of Start, takes 0.6 s.
- Of the 126 desktop apps 99 run an `.exe` and 7 an `.msc`. The others are web addresses, documents and folders; Windows' own menu has no "Run as administrator" for those.
- Loading 186 icons takes 5-10 s on the worker thread, at background priority too. Icons are held in memory twice today: about 98 of the app's 183 MB (calculated).

Calls of this plan's own (each a [C] for the user to check on the device):
- **Row:** 56 DIP high, in columns 320 DIP apart, filled top to bottom. A 40 DIP plate in the tile's colour with the icon, then the name. "NEW" stands under the name, in the accent colour made light enough to read.
- **Headings:** "#" for digits and signs, then A to Z, then "Other" for other alphabets. An accent doesn't count: "É" is under E. By date: Today, This week (7 days), This month (30 days), Earlier; newest first.
- **"by name ⌄"** beside the title "Apps" opens a menu with "by name" and "by date installed". The choice is remembered.
- **The swipe** follows the finger. Let go: a flick of 500 DIP/s decides by its direction, else the nearer page wins; 367 ms on the main curve.
- **Which way a pan goes** is decided once, when it leaves the 8 DIP slop: more upright than sideways changes the page, else it scrolls.
- **The background and the buttons at the top right** stay where they are while the pages move.
- **Start opens on its tiles,** never on All Apps.
- **A pinned app** becomes a medium tile at the end of the last group if that has no name, else in a new group after it. All Apps stays open. "Unpin" removes all tiles of that app.
- **"New"** means: it wasn't there when metro11 first looked, and it was installed after that moment. Opening it from metro11 ends it. An app that comes back after an uninstall isn't new.
- **The letters** (pinch, Ctrl + wheel, "-"): one square per heading, 70 DIP with 10 DIP between. A tap goes to that heading.
- **Memory:** every app's icon is kept, about 50 MB for 186 apps; Task 1 saves as much where all apps are pinned. With few tiles the app uses more than today. The rows' pictures take about 20 MB of graphics memory at 125% (calculated).
- **"Run as administrator"** leaves Start open until Windows' question is answered: "Yes" closes it, "No" leaves it as it was.

## Global Constraints

- Windows 11 24H2 and newer; ARM64 and x64 builds. Runs as a normal user, never elevated, no `uiAccess`, no network. One instance. Per-monitor DPI aware (v2).
- "The UI thread never waits on the shell, another app's window or the network while Start is open. Its only disk work is our own small files." Icons, dates and `SHOpenFolderAndSelectItems` run on worker threads.
- "Anything that follows a finger is at most one frame behind the latest touch position." "No dropped frames." So nothing on the UI thread takes more than 8 ms while a finger is down.
- "Taps launch what they show": a tap that became a hold, a drag, a pan, a page swipe or a pinch never launches.
- `start.json`: as Plan 4b. An unreadable file is never saved over; hidden tiles keep their place; no layout grows past `kMaxTiles`.
- Typed text stays in memory only until it is passed on, and is never logged.
- Units: Start's DIPs, pointer positions (`Layer::ToDip`) and both scroll positions agree at 100%, 120% and 140%; text sits on whole pixels at rest.
- "An old animation never touches a newer opening." "No stale overlays." Every way to close Start works on both pages, in mid-swipe, with a menu open and with letters showing.
- The build prints no `warning C`; every test passes.

## Review Focus

1. **One pointer, one meaning,** now on two pages: tap, hold, hold-and-drag, sideways pan, page swipe, pinch, right-click, wheel; each also interrupted by a cancel, a rebuild and a close.
2. **The page is always current:** app list, icons, NEW, colours, scale and rotation, on whichever page is showing and in mid-swipe.
3. **The layout never loses a tile** when pinning and unpinning, hidden tiles and a layout at its limit included.
4. **Typed letters** arrive complete and in order in Windows Search, or nowhere; never in another app.
5. **No regressions** on Start: opening time, drag, zoom, flip, keyboard.

## File Structure

```
src/core/                         metro11_core: pure logic, CTest tests beside it
  app_order.h/.cpp (+_test)       All Apps: headings, order, which row in which column
  seen_apps.h/.cpp (+_test)       which apps are new; apps.json
  page_swipe.h/.cpp (+_test)      how far a swipe has turned the page, and where it ends
  layout_edit.*                   + pin and unpin an app
  drop_target.*, start_grid.*     + the geometry of a drag and of the arrow keys, out of src/app
src/app/
  scroller.h/.cpp                 a page's scrolling (out of start_view.cpp), one per page
  turn.h/.cpp                     a number that runs from 0 to 1 in the compositor (out of start_zoom.cpp)
  apps.*                          + install dates; every app's icon
  new_apps.h/.cpp                 apps.json: what is new, what was opened
  apps_view.h/.cpp                what All Apps shows: rows, headings, letters, hit tests
  apps_page.h/.cpp                the page's life: building in steps, the swipe, the app's menu, sorting
  typing.h/.cpp                   typed letters to Windows Search
  keys.*                          + holds the keyboard back while Windows Search opens
  start.cpp                       opening and closing, the keyboard, which pointer means what, on both pages
```

The build and test command, in every task: `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build.ps1 -Arch arm64`. It must end with `100% tests passed` and print no `warning C`.

---

### Task 1: Start opens faster and uses less memory

**Files:** `src/app/apps.*`, `src/app/start_view.*`, `src/app/splash.*`, `src/app/ui.*`, `src/app/start.cpp`.

From Plan 4b's final review. All Apps adds a second page of 186 rows, so this comes first.

- `App::icon` becomes `std::shared_ptr<const Pixels>` (null until loaded). A new app list shares the pictures of the old one.
- A tile is drawn again only when something it shows has changed: app, size, scale, colour, accent, name or icon. Otherwise `BuildView` reuses its brush. The kept brushes go when the graphics device is replaced (`ui.cpp`), and those of tiles no longer shown go at the next build.
- What Start shows doesn't change in any way.

- [ ] **Step 1:** Note the numbers before: `start: open in N ms` for the first and three later openings with the 188-tile test layout, and the process's private memory (the controller has them: 50-100 ms, 182 MB).
- [ ] **Step 2:** Build it. All tests pass. In the report: every place that read `App::icon`, and what happens to a kept brush on a lost device, another scale, another accent and an app's new name.
- [ ] **Step 3:** Commit: `perf: Start redraws only the tiles that changed, and holds each icon once`
- [ ] **Step 4:** With the user's next copy, read the numbers again from the log. Expected: later openings under 40 ms, about 50 MB less.

### Task 2: Ready for a second page

**Files:** create `src/app/scroller.h/.cpp`, `src/app/turn.h/.cpp`; modify `src/app/start.cpp`, `start_view.*`, `start_zoom.*`, `start_edit.cpp`, `src/core/drop_target.*`, `src/core/start_grid.*` and their tests, `src/app/app.h`, `app.cpp`, `src/app/CMakeLists.txt`.

No change in behaviour, except the notice in the last point.

- `Scroller`: the interaction tracker with its owner, position, end and the `ScrollTo` / `ScrollBy` / `ScrollStep` / `ScrollSteadily` / `ScrollGlide` functions of `start_view.cpp`, as a class. Start keeps its functions, which use Start's own `Scroller`.
- `Turn`: `start_zoom.cpp`'s share with its running-out remainders, as a class: follow a finger, turn to 0 or 1, and give the name of the property an expression reads.
- What is under the pointer becomes one value in `start.cpp`: `struct Target { enum Kind { Nothing, Tile, Group, Button } kind; int index; };`. It replaces `PressState::tile` with its `-2 - i` for buttons, and `group`.
- The geometry of a drag moves to core, with this interface, and `start_edit.cpp` uses it (it still snaps the groups' edges to whole pixels, as today):

```cpp
// drop_target.h
struct DragPlaces {
    std::vector<float> groups;                      // each group's left edge
    std::vector<std::pair<float, float>> tiles;     // each tile's place in its group, numbered through all groups as before the drag
};
// How it looks while the tile at `from` is held over `to`. `lefts`: the groups' left edges as the drag began. A group
// keeps its edge unless one before it grew.
DragPlaces PlacesWith(const std::vector<std::vector<TileSize>>& groups, const std::vector<float>& lefts, TileRef from,
                      const Drop& to, int rows);
// start_grid.h
enum class Way { Left, Right, Up, Down };
// The arrow keys' next tile: the nearest wholly that way, by the distance along it plus twice the distance across.
// `from` itself if there is none.
int NextTile(const std::vector<TileRect>& tiles, int from, Way way);
```

- A layout change that can't be saved (Plan 4b only logs it) shows a tray notice, once per start of the mode: "metro11 can't save your Start layout, so changes will be lost when it closes." The tray icon is `app.cpp`'s own, so `app.h` gets `void NotifyStart(const wchar_t* text);`, a notice with the title "Start layout"; Task 6 uses it too.

- [ ] **Step 1:** Add the tests to `drop_target_test.cpp` (it needs `<map>`, `<random>` and `start_grid.h`) and `start_grid_test.cpp`; they fail to compile. The first one goes at the very top of `main`: further down its names hide others there, which is `warning C4456`.

```cpp
    // A group that grows pushes the later ones right.
    CHECK(PlacesWith({{TileSize::Medium, TileSize::Medium, TileSize::Medium, TileSize::Medium}, {TileSize::Medium}, {TileSize::Medium}},
                     {0, 390, 620}, {2, 0}, {false, {0, 4}}, 2).groups == std::vector<float>{0, 550, 780});
    // It lands where it showed: whatever is dropped where, each tile is drawn in its group where the drag had it.
    std::mt19937 random(1);
    const auto any = [&](size_t n) { return size_t(random() % n); };
    for (int i = 0; i < 2000; ++i) {
        StartLayout l;
        std::vector<std::vector<TileSize>> sizes;
        std::map<std::wstring, size_t> number;   // the app's tile, numbered through all groups
        for (size_t g = 0, groups = 1 + any(4); g < groups; ++g) {
            l.groups.emplace_back();
            sizes.emplace_back();
            for (size_t t = 0, tiles = 1 + any(9); t < tiles; ++t) {
                const TileSize size = TileSize(any(4));
                const std::wstring app = std::to_wstring(number.size());
                number.emplace(app, number.size());
                l.groups[g].tiles.push_back({app, size});
                sizes[g].push_back(size);
            }
        }
        const int rows = 2 + int(any(5));
        const std::vector<GroupRects> placed = PlaceTiles(sizes, rows);
        std::vector<float> lefts;
        for (const GroupRects& g : placed) lefts.push_back(g.x);
        TileRef from{any(sizes.size()), 0};
        from.tile = any(sizes[from.group].size());
        const float x = float(any(size_t(GridWidth(placed)) + 120)) - 60, y = float(any(size_t(rows) * 160));
        const Drop to = FindDrop(sizes, from, rows, x, x, y);
        if (to.newGroup) continue;
        const DragPlaces shown = PlacesWith(sizes, lefts, from, to, rows);
        MoveTile(l, from, to.before);
        for (const TileGroup& g : l.groups) {
            std::vector<TileSize> now;
            for (const Tile& t : g.tiles) now.push_back(t.size);
            const GroupRects r = PlaceTiles({now}, rows)[0];
            for (size_t t = 0; t < g.tiles.size(); ++t)
                CHECK(shown.tiles[number.at(g.tiles[t].app)] == std::pair(r.tiles[t].x, r.tiles[t].y));
        }
        for (size_t g = 0; g < lefts.size(); ++g) CHECK(shown.groups[g] >= lefts[g]);   // none moves left under the finger
    }
```

```cpp
    // the arrow keys: a b / c d, then a wide tile e to the right
    const std::vector<TileRect> tiles = {{0, 0, 150, 150}, {160, 0, 150, 150}, {0, 160, 150, 150}, {160, 160, 150, 150}, {390, 160, 310, 150}};
    CHECK(NextTile(tiles, 0, Way::Right) == 1 && NextTile(tiles, 0, Way::Down) == 2);
    CHECK(NextTile(tiles, 3, Way::Left) == 2 && NextTile(tiles, 3, Way::Up) == 1);
    CHECK(NextTile(tiles, 1, Way::Right) == 4 && NextTile(tiles, 3, Way::Right) == 4);
    CHECK(NextTile(tiles, 4, Way::Left) == 3);
    CHECK(NextTile(tiles, 0, Way::Left) == 0 && NextTile(tiles, 4, Way::Right) == 4);   // none that way
```

- [ ] **Step 2:** Move the code; the tests pass. Plan 4b's throwaway harnesses report 0 problems before the move and after it: `.superpowers/keep/drag-harness` (its `sync.sh` and `run.ps1` need the new files), and the zoom's, `harness-zoom` and `harness-zoom-sim`, there too. The PC must be unlocked, but for `harness-zoom-sim`: locked, the others see no frames and report "nothing seen" (the kept `out.txt`, 219 problems, looks like such a run). List every changed function body in the report.
- [ ] **Step 3:** Commit: `refactor: scrolling, turning and the press target ready for a second page`

### Task 3: The rules of All Apps

**Files:** create `src/core/app_order.h/.cpp/_test.cpp`, `src/core/page_swipe.h/.cpp/_test.cpp`, `src/core/seen_apps.h/.cpp/_test.cpp`; modify `src/core/layout_edit.*`, `src/core/layout_edit_test.cpp`, `src/core/settings.*`, `src/core/settings_test.cpp`, `src/core/CMakeLists.txt`.

```cpp
// app_order.h
struct AppEntry {
    std::wstring name;
    int day = 0;   // installed on this day (days since 1970, local time); 0: unknown
};
enum class AppSort { Name, Date };
struct AppSection {
    std::wstring title;
    std::vector<size_t> apps;   // indices, in order; never empty
};
// By name: "#", A to Z, "Other"; as Windows sorts words, numbers by their value. By date: "Today", "This week",
// "This month", "Earlier"; newest first, then by name; an unknown day comes last.
std::vector<AppSection> SortApps(const std::vector<AppEntry>& apps, AppSort sort, int today);

struct AppCell {
    int column = 0, row = 0;
    bool operator==(const AppCell&) const = default;
};
struct AppPlaces {
    std::vector<AppCell> headings;             // one per section
    std::vector<std::vector<AppCell>> apps;    // one per app of each section
    int columns = 0;
};
int AppRows(float heightDip);   // rows of 56 DIP between 150 from the top and 80 from the bottom, at least 2
// Down each column, then the next. A heading takes a row, and never the last one of a column.
AppPlaces PlaceApps(const std::vector<size_t>& counts, int rows);

// page_swipe.h
float SwipeShare(float from, float upDip, float height);   // 0: Start, 1: All Apps; `from` as the finger went down
bool SwipeEndsOnApps(float share, float upVelocity);       // DIP/s; from 500 on its direction decides, else the nearer page

// seen_apps.h
struct InstalledApp {
    std::wstring id;
    int64_t installed = 0;   // Unix time; 0: unknown
};
struct SeenApps {
    int64_t since = 0;                         // when metro11 first looked; 0: it hasn't yet
    std::vector<std::wstring> known, fresh;    // fresh: new, and not opened yet
    bool operator==(const SeenApps&) const = default;
};
// Takes in the current list. The first time everything is known. Later an app not seen before is new if it was
// installed after `since`; one that isn't is known: Windows lists some apps late after signing in. One with no date is decided at a later look.
// Returns whether `s` changed. An app that is gone stays in `s`.
bool SeeApps(SeenApps& s, const std::vector<InstalledApp>& apps, int64_t now);
bool AppOpened(SeenApps& s, std::wstring_view id);   // it isn't new any more; returns whether it was
std::string SeenAppsToJson(const SeenApps& s);       // {"version":1,"since":1766500000,"known":["..."],"new":["..."]}
std::optional<SeenApps> SeenAppsFromJson(const std::string& json);

// layout_edit.h
bool IsPinned(const StartLayout& l, std::wstring_view app);
// A medium tile at the end of the last group if that has no name, else in a new group after it. False, and no change:
// it is pinned already, or the layout is full (kMaxTiles).
bool PinApp(StartLayout& l, std::wstring app);
void UnpinApp(StartLayout& l, std::wstring_view app);   // all its tiles; a group left empty goes too
```

`Settings` gets `bool appsByDate = false;`, in `settings.json` as `"appsByDate"`, read and written like `startWallpaper`.

- [ ] **Step 1:** Write the tests; they fail to compile.

```cpp
// app_order_test.cpp
#include "app_order.h"
#include "check.h"

namespace {
std::vector<std::wstring> Titles(const std::vector<AppSection>& s) {
    std::vector<std::wstring> t;
    for (const AppSection& x : s) t.push_back(x.title);
    return t;
}
}   // namespace

int main() {
    const std::vector<AppEntry> names = {{L"Zoom"}, {L"7-Zip"}, {L"calculator"}, {L"Edge"}, {L"\u00C9clair"}, {L"Camera"}, {L"\u041F\u0440\u043E"}, {L"App 10"}, {L"App 9"}};
    auto s = SortApps(names, AppSort::Name, 0);
    CHECK(Titles(s) == std::vector<std::wstring>{L"#", L"A", L"C", L"E", L"Z", L"Other"});
    CHECK(s[1].apps == std::vector<size_t>{8, 7});   // 9 before 10
    CHECK(s[2].apps == std::vector<size_t>{2, 5});   // upper and lower case don't matter
    CHECK(s[3].apps == std::vector<size_t>{4, 3});   // nor does an accent
    CHECK(s[5].apps == std::vector<size_t>{6});
    CHECK(SortApps({}, AppSort::Name, 0).empty());
    CHECK(SortApps({{L""}}, AppSort::Name, 0)[0].title == L"#");

    const int today = 20000;
    s = SortApps({{L"a", today}, {L"b", today - 3}, {L"c", today - 20}, {L"d", 19000}, {L"e", 0}, {L"f", today - 1}, {L"g", today - 3}, {L"h", today + 1}},
                 AppSort::Date, today);
    CHECK(Titles(s) == std::vector<std::wstring>{L"Today", L"This week", L"This month", L"Earlier"});
    CHECK(s[0].apps == std::vector<size_t>{7, 0});      // a day ahead (another clock) is today
    CHECK(s[1].apps == std::vector<size_t>{5, 1, 6});   // newest first; the same day by name
    CHECK(s[3].apps == std::vector<size_t>{3, 4});      // unknown last
    CHECK(SortApps({{L"a", today - 6}}, AppSort::Date, today)[0].title == L"This week");
    CHECK(SortApps({{L"a", today - 7}}, AppSort::Date, today)[0].title == L"This month");
    CHECK(SortApps({{L"a", today - 30}}, AppSort::Date, today)[0].title == L"Earlier");

    CHECK(AppRows(960) == 13 && AppRows(600) == 6 && AppRows(200) == 2);
    AppPlaces p = PlaceApps({3, 1}, 4);
    CHECK(p.headings == std::vector<AppCell>{{0, 0}, {1, 0}});
    CHECK(p.apps[0] == std::vector<AppCell>{{0, 1}, {0, 2}, {0, 3}} && p.apps[1] == std::vector<AppCell>{{1, 1}});
    CHECK(p.columns == 2);
    p = PlaceApps({2, 1}, 4);   // the second heading would be the last in its column
    CHECK(p.headings[1] == (AppCell{1, 0}) && p.apps[1][0] == (AppCell{1, 1}));
    p = PlaceApps({5}, 4);      // a section goes on in the next column without a heading
    CHECK(p.apps[0][3] == (AppCell{1, 0}) && p.apps[0][4] == (AppCell{1, 1}));
    p = PlaceApps({1, 1}, 4);
    CHECK(p.headings[1] == (AppCell{0, 2}) && p.columns == 1);
    CHECK(PlaceApps({}, 4).columns == 0);
}
```

```cpp
// page_swipe_test.cpp
#include "page_swipe.h"
#include "check.h"

int main() {
    CHECK(SwipeShare(0, 240, 960) == 0.25f && SwipeShare(1, -240, 960) == 0.75f);
    CHECK(SwipeShare(0, -100, 960) == 0 && SwipeShare(1, 100, 960) == 1);   // not past the ends
    CHECK(SwipeEndsOnApps(0.1f, 500) && !SwipeEndsOnApps(0.9f, -500));      // a flick decides
    CHECK(!SwipeEndsOnApps(0.4f, 499) && SwipeEndsOnApps(0.6f, -499));      // else the nearer page
    CHECK(SwipeEndsOnApps(0.5f, 0));
}
```

```cpp
// seen_apps_test.cpp
#include "seen_apps.h"
#include "check.h"

int main() {
    SeenApps s;
    CHECK(SeeApps(s, {{L"a", 100}, {L"b", 0}}, 1000));
    CHECK(s.since == 1000 && s.known.size() == 2 && s.fresh.empty());       // the first time nothing is new
    CHECK(!SeeApps(s, {{L"A", 100}, {L"b", 0}}, 2000) && s.since == 1000);  // any case
    CHECK(SeeApps(s, {{L"a", 100}, {L"new", 1500}, {L"late", 900}, {L"undated", 0}}, 2000));
    CHECK(s.fresh == std::vector<std::wstring>{L"new"});                    // the other two were only listed late
    CHECK(!SeeApps(s, {{L"a", 3000}, {L"new", 1500}}, 4000));               // an update isn't an installation
    CHECK(SeenAppsFromJson(SeenAppsToJson(s)) == s);
    CHECK(AppOpened(s, L"NEW") && s.fresh.empty() && !AppOpened(s, L"new") && !AppOpened(s, L"a"));
    CHECK(!SeeApps(s, {{L"new", 5000}}, 6000));                             // installed again: not new
    CHECK(!SeenAppsFromJson("[]") && !SeenAppsFromJson("{\"since\":\"x\"}") && !SeenAppsFromJson("{\"since\":1,\"new\":3}"));
    CHECK(SeenAppsFromJson("{\"since\":5,\"known\":[1,\"a\"]}")->known == std::vector<std::wstring>{L"a"});
    CHECK(!SeenAppsFromJson(std::string(100000, '[') + std::string(100000, ']')));
}
```

```cpp
// layout_edit_test.cpp, added
    StartLayout pins;
    CHECK(PinApp(pins, L"a") && pins.groups.size() == 1 && pins.groups[0].tiles[0].size == TileSize::Medium);
    CHECK(PinApp(pins, L"b") && pins.groups[0].tiles.size() == 2);          // the last group has no name: into it
    CHECK(!PinApp(pins, L"A") && IsPinned(pins, L"B") && !IsPinned(pins, L"c"));
    pins.groups[0].name = L"Work";
    CHECK(PinApp(pins, L"c") && pins.groups.size() == 2 && pins.groups[1].tiles[0].app == L"c" && pins.groups[1].name.empty());
    pins.groups[0].tiles.push_back({L"c"});                                 // a second tile of the same app, by hand
    UnpinApp(pins, L"C");
    CHECK(pins.groups.size() == 1 && pins.groups[0].tiles.size() == 2 && !IsPinned(pins, L"c"));
    UnpinApp(pins, L"gone");
    CHECK(pins.groups[0].tiles.size() == 2);
    StartLayout full{{{L"", std::vector<Tile>(kMaxTiles, Tile{L"x"})}}};
    CHECK(!PinApp(full, L"y") && full.groups[0].tiles.size() == kMaxTiles);
```

`settings_test.cpp` gets the two lines `startWallpaper` has, for `appsByDate`: a round trip with `true`, and a wrong type.

- [ ] **Step 2:** Implement. Compare words with `CompareStringEx` (the user's locale, `LINGUISTIC_IGNORECASE | SORT_DIGITSASNUMBERS`), take the heading's letter after `FoldStringW` with `MAP_COMPOSITE`, and app IDs with `SameText`. `SeenAppsFromJson` uses `ParseJsonObject`. All tests pass: 23.
- [ ] **Step 3:** Commit: `feat: the order of all apps, what is new, and pinning`

### Task 4: Dates, icons and new apps

**Files:** create `src/app/new_apps.h/.cpp`; modify `src/app/apps.*`, `src/app/start.h`, `start.cpp`, `src/app/splash.cpp`, `src/app/app.cpp`, `src/app/CMakeLists.txt`.

- `App` gets `int64_t installed` (Unix time, 0: unknown): for a packaged app the creation date of its data folder; for another the creation date of its shortcut, matched by display name, any case, the latest if there are several. A packaged app without the folder, and a desktop app without a shortcut, have none. Never `Package.InstalledDate`.
- `RefreshApps` works in two rounds. Each publishes a list and posts `kAppsMessage`.
  - **First:** the list and the pinned apps' icons, as today.
  - **Second:** the dates, then all other icons, at normal priority: at a background one it stood still on a busy PC. A message with wParam 1 says that every date that can be known is there; it comes once more when icons were still missing.
  - **Without an earlier list,** just after the start, the bare list goes out before both, so Start isn't empty while the icons load. At sign-in Start still opens only when icons are there.
  - Icons and dates that the previous list has are taken from it. So the Start menu folders are read only when an app has no date yet, not at every opening.
- The second round takes 5-10 s after the mode starts, and a refresh asked for meanwhile is skipped, as today. So the first round must have every icon Start needs:
  - With no pinned apps given (a first run), it takes the apps `FirstRunLayout` pins. `OnAppsChanged`'s first-run branch then redraws Start if it is open, and asks for no refresh of its own.
  - The retry at sign-in (`app.cpp`) passes no pinned apps today. It calls `void RefreshStartApps();`, new in `start.h`, which does.
  - `g_iconsDue` and the refresh after an import go: every app's icon is loaded anyway. `StopStart` then only calls `CloseStart(false)`, so it goes too.
- `new_apps`: `void SeeAppList();` (only after a complete list: in the first round a new app has no date yet, and `SeeApps` would count it as known for good), `bool IsNewApp(const std::wstring& id);`, `int NewAppCount();` (only installed ones), `void NoteAppOpened(const std::wstring& id);`. The state lives in `apps.json` in the data folder, written with the same safe write as our other files. A missing or broken file starts afresh: nothing is new. One that can't be read isn't saved over; until the next start nothing is new.
- `NoteAppOpened` is called in `OpenSplash`, which every tile and row goes through.

- [ ] **Step 1:** Build it. All tests pass. Commit: `feat: install dates, every app's icon, and which apps are new`
- [ ] **Step 2:** A throwaway program outside the repo prints, for the real app list, how many apps have a date and how many icons were loaded, with the time of each round. No names in the report. Expected on this PC: 186 of 186 dates; the first round as fast as today (0.6 s once the pinned icons are there), and the second one of a later refresh next to nothing.

### Task 5: The page

**Files:** create `src/app/apps_view.h/.cpp`, `src/app/apps_page.h/.cpp`; modify `src/app/start.cpp`, `start_view.*`, `start_zoom.*`, `look.h`, `motion.h`, `src/app/CMakeLists.txt`.

```cpp
// apps_view.h: what All Apps shows. UI thread only. DIPs are Start's, from the monitor's top-left.
struct AppRow {
    std::wstring app;               // the Apps folder ID
    D2D1_RECT_F rect;               // the whole row, with the page scrolled to the start
    D2D1_RECT_F plate;              // the icon's square: the flip starts from it
    ui::wuc::SpriteVisual visual{nullptr};   // the whole row, drawn as one picture
};
const std::vector<AppRow>& AppRowViews();
int AppRowAt(D2D1_POINT_2F p);      // as it is scrolled; -1: none
Scroller& AppsScroller();

// apps_page.h
bool OnAppsPage();                  // the page Start shows or is on its way to
bool PageMoving();                  // it is still on its way, or under a finger
void TurnPage(bool toApps);         // from wherever it is
void BeginSwipe();
void SwipeTo(float upDip);          // since BeginSwipe
void EndSwipe(float upVelocity);
void PrepareAppsPage();             // after an opening, and when what it shows has changed: builds in steps of 2 ms (5 for rows missing on the screen while no pointer is down), column by column; one drawing can take longer
void ResetPage();                   // Start's own page, at once: for an opening
```

- Values: see "Calls of this plan's own". The title "Apps" stands where "Start" does. The down arrow is a 40 DIP button at Start's left margin, 16 DIP from the bottom; All Apps has the up arrow in the same place. The line "1 new app installed" / "N new apps installed" stands to the right of the down arrow, 14.67 DIP, and is part of that button; it is there only when there are any.
- Ways there and back: swipe up / down by touch or pen; the arrows; Ctrl + Tab; Esc on All Apps goes back to Start, the next one closes it. Swiping down on Start, and up on All Apps, does nothing.
- A swipe starts from a press on a tile, a row or empty space, not from a button, in mid-drag, or zoomed out. The press on a tile or row ends as with a pan.
- If the page isn't ready when a swipe or a tap on the arrow needs it, it moves in as it is, and the steps go on: the columns on the screen come first. Building the rest at once would hold up the finger: Start's 188 tiles take 50-100 ms.
- A row whose icon isn't loaded yet shows its plate alone, in the accent colour, as a tile does.
- The page keeps its place while Start stays open, and starts at its beginning at the next opening.
- The page is built again when the app list, an icon, NEW, the accent, the size, the sort or the monitor changes; rows that didn't change keep their brushes, as Start's tiles do since Task 1. In mid-swipe it is built when the finger has lifted.
- Closing plays from the page that shows, with the same motion as Start's.

- [ ] **Step 1:** Build it, with rows that can be scrolled and pressed but not yet used. All tests pass. Commit: `feat: All Apps, one swipe up from Start`
- [ ] **Step 2:** In the report: the time of each building step with 186 rows, from a harness without a window; and traces of a slow swipe up and back, a flick from a tile, a swipe that starts sideways, a second finger in mid-swipe, a list refresh and a rotation in mid-swipe, closing in mid-swipe, opening again.
- [ ] **Step 3:** Device check with the user: swipe up and down slowly and quickly, by touch; the arrows; Ctrl + Tab; scrolling the page; Esc twice; the same at 140%.

### Task 6: Using it

**Files:** `src/app/apps_page.*`, `src/app/apps_view.*`, `src/app/start.cpp`, `src/app/start_edit.*`, `src/app/launch.*`.

- **Tap or click** a row, or Enter: the app opens as from its tile, with the flip from the row's plate. `OpenSplash` takes a drawing of just that square as `face`, not the row's: it is drawn at the tap, at 6 times the monitor's scale, because it grows about 12-fold before it is edge-on. The "Always open a new window" switch belongs to tiles; from All Apps a tap goes to the open window.
- **Hold (500 ms), right-click, or the Menu key:** the menu at the row:
  - "Pin to Start", or "Unpin from Start" if it is pinned. Through `ChangeLayout`, so it is saved and backed up as every change; Start shows it when the user goes back. The layout full: `NotifyStart`. So do failures: a file that is gone, an app Windows couldn't start as administrator, a second request while Windows still asks about the first.
  - "Uninstall": for a packaged app `ms-settings:appsfeatures-app?<package family name>`, else `ms-settings:appsfeatures`.
  - Only for an app whose `exe` ends in `.exe` or `.msc`:
    - "Open file location": `SHOpenFolderAndSelectItems` on a worker thread, after `AllowSetForegroundWindow` as in `ShellOpen`.
    - "Run as administrator": `ShellExecuteExW` with the verb `runas` on the app's Apps folder item, on a worker thread, with Start's window as `hwnd`. Start keeps the foreground until the call returns. Without an owner window in the foreground Windows asks only by a blinking button on the taskbar, and ours is hidden. Once the app has started, Start closes and `NoteAppOpened` is called. A "No" (`ERROR_CANCELLED`) is not an error and shows nothing; Start stays. On a PC that doesn't dim the screen for the question, it is a window of `consent.exe` on our desktop: until the call returns, that one taking the foreground doesn't close Start.
  - Start closes for "Uninstall", and for "Open file location" once the file is found.
- **Mouse:** the wheel scrolls; a press that moves doesn't drag a row.
- **Keyboard:** the arrow keys use `NextTile` on the rows, with the same frame as Start's; the focus is dropped when the page changes.
- **"by name ⌄"**: a menu with a tick at the current order. A choice is saved, and the page is built again from its beginning.

- [ ] **Step 1:** Build it. All tests pass. Commit: `feat: open, pin, uninstall and sort in All Apps`
- [ ] **Step 2:** Device check with the user: tap an app that is closed and one that is open; pin and go back; unpin; each menu item, "Run as administrator" with Yes and with No; by date.

### Task 7: Letters

**Files:** `src/app/apps_view.*`, `src/app/apps_page.*`, `src/app/start.cpp`.

- On All Apps a pinch, Ctrl + wheel down, Ctrl + minus or the "-" button shows one square for each heading the page has, in columns from the top left, in the accent colour, white text. Squares are 70 DIP for letters and 310 x 70 DIP for the headings by date.
- The rows shrink to 0.7 and fade out while the squares grow from 1.3 and fade in, 300 ms on the main curve; the way back is the reverse. It doesn't follow the fingers: a pinch switches once their distance is under 0.8 of the first one, a spread once it is over 1.25.
- A tap on a square goes back with that heading at the left margin, as far as the scroll allows. Esc, a spread, Ctrl + wheel up and Ctrl + plus go back to where the page was.
- As in Start's zoomed-out view: no row can be pressed there or during the turn, a swipe down still goes to Start, and the arrow keys do nothing.
- On a very low screen (under about 460 DIP: 1080p at 175% with Start at 140%) the last squares end below the screen. The rows still reach every app.

- [ ] **Step 1:** Build it. All tests pass. Commit: `feat: the letters of All Apps`
- [ ] **Step 2:** Device check with the user: pinch, tap a letter near the end, back; the same by date, by wheel and by key.

### Task 8: Typing on Start

**Files:** create `src/app/typing.h/.cpp`; modify `src/app/start.cpp`, `src/app/actions.*`, `src/app/keys.*`, `src/app/CMakeLists.txt`.

Windows has no documented way to open its search with a text in it (the `ms-search:` scheme is for "internal Windows components"). So: open it as the Search button does, and type into it once it is there. Two traps:
- **A capital first letter:** Win + S while Shift is down is Win + Shift + S, Windows' screenshot tool. So Shift is let go first and, if it was down, pressed again after Win + S, in the same `SendInput`: else "2024" on a French keyboard, or a word in capitals, goes on without it.
- **The order:** a letter typed after Search has come forward, but before our text is sent, would stand before it. So from the first letter on, the keyboard hook in `keys.cpp` holds the keys back, and they are sent after the text.

- [ ] **Step 1: Try it first, with the user at the PC.** A throwaway program outside the repo, with a window and a hook of its own, does what Step 2 describes and logs the times, never the text. The user types "Calculator" as fast as they can, with the capital C. Ten runs, on the user's yes. Try sending at once when `SearchHost.exe` has the foreground, then 50, 100 and 200 ms after that. If no wait gives 10 of 10, complete and in order, stop: leave typing out, say so in the spec, and tell the user.
- [ ] **Step 2:** Build it, with the wait found in Step 1:
  - A printable character on either page, with no menu, name box or drag: it is kept, the hook starts holding, Windows Search opens, and Start stays until that has the foreground. Printable is a `WM_CHAR` from 0x20 on, but not 0x7F: that includes letters made with AltGr, and leaves out what Ctrl and Alt make. What still reaches Start after that is kept too.
  - `keys.h` gets `HoldKeys` and `TakeHeldKeys`. Taking doesn't end the holding, or the next keys would overtake these: take and send go on until nothing new came meanwhile (`key_hold.h`, from the trial). The hook runs on a thread of its own, so the held keys are shared under a lock. It keeps every press and release in order, except injected ones, Win, and what is pressed with Win. It stops by itself after 2.5 s, so a hung app never leaves the keyboard dead.
  - When `SearchHost.exe` has the foreground, the kept text and then the held keys are sent in one `SendInput`. Just before, the foreground is checked again. So Backspace, Space and Enter typed meanwhile do in Search what they do there.
  - If it isn't Windows Search, or 2 s have passed without it: the text and the held presses are dropped. Only the held releases are sent, so no key stays down.
  - The log says that text was passed on or dropped, never which.
  - Before the first letter, Space and Enter do what they do today while a tile or row has the frame; without one, Space is ignored.
  - All tests pass. Commit: `feat: typing on Start searches`
- [ ] **Step 3:** Device check with the user: type fast, also with a capital first letter and with a space in it; another input language; Esc in Search. The touch keyboard: its keys probably count as injected (untested). Then they aren't held, and a very quick one could come out of order.

### Task 9: Checklist and device session

**Files:** `docs/checklists/robustness.md`

- [ ] **Step 1:** Add a section `## All Apps (plan 4c)` with these rows (L for list: A1-A12 are Plan 2's, and two of those are still open):

| # | Do | Expect |
| --- | --- | --- |
| L1 | Swipe up slowly, quickly, half way and back; the arrows; Ctrl + Tab | The page follows the finger, and settles without a jump. |
| L2 | Swipe up at once after opening Start; once more within 5 s of starting metro11 | All Apps is there, complete, without a hitch. Just after the start icons may still be missing; they come by themselves within about 10 s. |
| L3 | Scroll All Apps from end to end | Smooth; headings and names sharp at 100%, 120% and 140%; every app of Windows' own list is there. |
| L4 | Tap an app that is closed, one that is open, one that is minimized | As from a tile: it flips from its icon. |
| L5 | Pin an app; back to Start; restart metro11 | A medium tile at the end; still there after the restart. |
| L6 | Unpin it from All Apps | Its tile is gone; an empty group goes with it. |
| L7 | Uninstall, on a Store app and on a desktop app | Windows' page for it, or the list of apps. |
| L8 | Open file location; Run as administrator, with Yes and with No | Its folder with the file marked; Windows' question comes to the front, not as a blinking taskbar button; No leaves Start open as it was. A web address or a document has neither item. |
| L9 | Install an app from the Store and one with a setup program; open Start twice | "2 new apps installed"; both have NEW; opening one leaves "1 new app installed". |
| L10 | Update a Store app | It isn't NEW, and keeps its place by date. (A setup program that makes a new shortcut can move its app by date.) |
| L11 | By date, by name; restart metro11 | The order changes at once and is remembered. |
| L12 | Pinch, tap a letter; the same by wheel, key and "-" | The heading is at the left margin. |
| L13 | Type "Calculator" fast on Start, and on All Apps | Windows Search shows all of it, in order; no screenshot tool. |
| L14 | In mid-swipe and on All Apps: Win+C, Alt+Tab, rotate the screen, exit the mode | As on Start; nothing is left on the screen; the next opening shows the tiles. |
| L15 | Suspend the app process on All Apps | The watchdog clears it in about 3 s. |
| L16 | Plan 4b's E1, E5, E8 and E15 once more | As before. |

- [ ] **Step 2:** Run the rows with the user, fill in the results, and commit: `docs: record the plan 4c device session results`
- [ ] **Step 3:** Ask the user for the yes to push Plans 4a, 4b and 4c.

---

## Self-review notes (writer's check against the spec)

- **9.5 "All Apps":** swipe and arrows Task 5; the list Task 4-5; A-Z and by date Tasks 3, 6; the jump list Task 7; pinning Tasks 3, 6; "NEW" Tasks 3-5; the search box stays the Search button at the top right, which is on both pages; tapping Task 6.
- **9.5 "Typing on Start":** Task 8, with a way out if it isn't reliable.
- **Plan 4b's final review:** icons held twice and tiles redrawn, Task 1; geometry tests, the notice for a failed save, the press target, Task 2. Not taken: tests for a dragged group's places and for which tile is which after a change (both read the views), the three look-ups of a window's program and the four sets of one-pointer rules stay as they are.
- **Test counts:** 20 today; 23 after Task 3. The tests of Tasks 2 and 3 were compiled with MSVC (`/W4`) and pass against a prototype.
- **Accepted risks:** an update that changes a desktop app's ID (4 of 186 IDs here have a version number in them) shows it as NEW. An app opened from elsewhere, by its own setup program say, stays NEW until it is opened from metro11.
