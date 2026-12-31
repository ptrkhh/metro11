#include "start.h"
#include <windowsx.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "account.h"
#include "actions.h"
#include "app.h"
#include "apps.h"
#include "apps_page.h"
#include "apps_view.h"
#include "charms.h"
#include "corners.h"
#include "edges.h"
#include "files.h"
#include "flip_limits.h"
#include "keys.h"
#include "launch.h"
#include "live_tiles.h"
#include "look.h"
#include "maximizer.h"
#include "menu.h"
#include "motion.h"
#include "name_box.h"
#include "new_apps.h"
#include "notifications.h"
#include "pan_velocity.h"
#include "pane.h"
#include "program_icons.h"
#include "same_text.h"
#include "search_flip.h"
#include "splash.h"
#include "start_background.h"
#include "start_edit.h"
#include "start_grid.h"
#include "start_layout.h"
#include "start_view.h"
#include "start_zoom.h"
#include "switcher.h"
#include "typing.h"
#include "ui.h"
#include "windows.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

HWND g_app = nullptr;
bool g_firstRun = false;
bool g_open = false, g_active = false;
unsigned g_generation = 0;   // so an old close animation can't hide a newer opening

constexpr UINT_PTR kHoldTimer = 1;          // on Start's window, while a finger or pen may become a hold
constexpr float kMouseSlop = 4;             // the mouse drags a tile or group once it has moved this far [C]
constexpr UINT_PTR kDragTimer = 2;          // while a tile or group is dragged
constexpr UINT_PTR kAnswerTimer = 3;        // Windows' question has gone, and its answer is on its way
constexpr UINT kAnswerMs = 500;             // so long at most: measured 3 to 60 ms
constexpr UINT_PTR kSearchTimer = 4;        // while Windows Search is over Start, or what was opened from it isn't known yet
constexpr UINT kSearchMs = 50;
constexpr UINT_PTR kIconTimer = 5;          // the same, while a menu or small window of an icon's program is
constexpr int kNoMenuTicks = 20;            // of that timer, after a menu closed: what was chosen has so long to open its window [C]
constexpr ULONGLONG kLeftMs = 1000;         // how long after Esc or Win+S a window can come forward because Windows Search closed [C]
constexpr UINT kDragTickMs = 30;            // how often a resting pointer looks for its tile's or group's place
constexpr float kWheelVelocity = 900;       // DIP/s per mouse-wheel notch: about 300 DIP of travel [C]

struct Target {                             // what lies under a pointer
    enum Kind { Nothing, Tile, Group, Button, Row, Letter } kind = Nothing;   // a group: zoomed out all of it, else its name's line
    int index = -1;                         // in TileViews(), GroupViews(), Buttons(), AppRowViews() or AppLetters()
};
struct PressState {                         // the one pointer down on Start
    bool down = false;
    UINT32 id = 0;
    D2D1_POINT_2F at{};                     // where it went down, Start DIPs
    float startPosition = 0;                // the page's scroll then
    bool panning = false;
    Target on;                              // what it pressed; Nothing also once the press can't use it any more
    bool right = false;                     // made with the right mouse button (or the pen's): for a menu
    bool held = false;                      // it opened or closed a menu or the name box, or lifted its tile or group: letting go does nothing
    bool swiping = false;                   // its pan turns the page: an upright one, or it stopped a page on its way
} g_press;
struct PinchState {                         // a second finger down: with g_press's, whose `at` is then where it is now
    bool on = false;
    UINT32 id = 0;
    D2D1_POINT_2F at{};                     // where it is now
} g_pinch;
PanVelocity g_velocity, g_velocityY;
bool g_appsDue = false;                     // a new app list came while a pointer was down
int g_newShown = 0;                         // how many new apps Start's page says there are
constexpr ULONGLONG kAskedMs = 150'000;     // "Run as administrator" without an answer is lost then: Windows' question gives up after 2 minutes
struct Asked {                              // the last app of "Run as administrator", until that is over
    std::wstring id, name;
    LPARAM request = 0;                     // its answer brings this back
    ULONGLONG ms = 0;                       // GetTickCount64 as it was asked
} g_asked;                                  // empty: none
struct Located {                            // an app of "Open file location"
    std::wstring id, name, file;
    std::optional<TileRef> tile;            // the menu was at it, or at the app's row
    unsigned generation;                    // g_generation then
};
std::vector<Located> g_located;             // all of them: FindFile's `request` is an index
int g_focus = -1;                                // the keyboard's tile, or on All Apps its row, or -1
wuc::SpriteVisual g_frame{nullptr};              // its frame, inside the tile's visual: it slides along; or among the rows

Scroller& PageScroller() { return OnAppsPage() ? AppsScroller() : TilesScroller(); }
bool SmallView() { return ZoomedOut() || LettersShown(); }   // instead of tiles or rows: no scrolling, no keyboard's frame

void ShowFocus(bool scroll = true) {
    if (g_frame) g_frame.Parent().Children().Remove(g_frame);
    g_frame = nullptr;
    const bool row = OnAppsPage();
    if (g_focus < 0 || size_t(g_focus) >= (row ? AppRowViews().size() : TileViews().size())) return;
    const D2D1_RECT_F r = row ? AppRowViews()[size_t(g_focus)].rect : TileViews()[size_t(g_focus)].rect;
    const float w = r.right - r.left + 8, h = r.bottom - r.top + 8;
    g_frame = ui::Sprite(w, h, StartMon().scale, [w, h](ID2D1DeviceContext* dc) {   // 2 DIP, 2 DIP outside the tile
        ui::FillRect(dc, {0, 0, w, 2}, look::kText);
        ui::FillRect(dc, {0, h - 2, w, h}, look::kText);
        ui::FillRect(dc, {0, 0, 2, h}, look::kText);
        ui::FillRect(dc, {w - 2, 0, w, h}, look::kText);
    });
    const float x = row ? r.left : 0, y = row ? r.top : 0;   // a row may not be drawn yet, so the frame isn't inside it
    g_frame.Offset({ui::Snap(x - 4, StartMon().scale), ui::Snap(y - 4, StartMon().scale), 0});
    (row ? AppRowsVisual() : TileViews()[size_t(g_focus)].visual).Children().InsertAtTop(g_frame);
    if (!scroll) return;
    // scroll it into view, keeping the page margin
    Scroller& page = PageScroller();
    if (r.left - page.Position() < look::kStartLeft) page.ScrollTo(r.left - look::kStartLeft);
    else if (r.right - page.Position() > StartMon().w - look::kStartLeft)
        page.ScrollTo(r.right - (StartMon().w - look::kStartLeft));
}

void DropFocus() {
    if (g_focus < 0) return;
    g_focus = -1;
    ShowFocus();
}

void MoveFocus(Way way) {
    std::vector<TileRect> tiles;
    const auto add = [&tiles](const D2D1_RECT_F& r, float less) { tiles.push_back({r.left, r.top, r.right - r.left, r.bottom - r.top - less}); };
    if (OnAppsPage()) {
        for (const AppRow& r : AppRowViews()) add(r.rect, 1);   // they touch, and in whole pixels they can overlap a little
    } else {
        for (const TileView& t : TileViews()) add(t.rect, 0);
    }
    if (tiles.empty()) return;
    const int next = g_focus < 0 ? 0 : NextTile(tiles, g_focus, way);
    // Headings make the columns of rows uneven: up and down end with the column, not at a row of another that begins higher.
    if (OnAppsPage() && g_focus >= 0 && (way == Way::Up || way == Way::Down) && tiles[size_t(next)].x != tiles[size_t(g_focus)].x) return;
    g_focus = next;
    ShowFocus();
}

void PrepareRows() {   // PrepareAppsPage, which numbers the rows anew: the keyboard stays on its app
    const std::wstring app = OnAppsPage() && g_focus >= 0 ? AppRowViews()[size_t(g_focus)].app : L"";
    if (!app.empty()) DropFocus();   // its frame lies among the rows
    PrepareAppsPage();
    if (app.empty()) return;
    const std::vector<AppRow>& rows = AppRowViews();
    const auto now = std::find_if(rows.begin(), rows.end(), [&app](const AppRow& r) { return r.app == app; });
    g_focus = now == rows.end() ? -1 : int(now - rows.begin());
    ShowFocus(false);   // the page stays scrolled where it was
}

bool Asking() { return !g_asked.id.empty() && GetTickCount64() - g_asked.ms < kAskedMs; }   // Windows may be asking the user

// Windows' own windows that Start stays open under: its panels, Click to Do, Windows Search [U], and the question whether an app
// may run as administrator.
// So does a menu or a small window of the program whose icon was clicked: a menu lies over Start, and its owner, which has the
// foreground, is mostly hidden. A window that Start would cover isn't one, nor are Explorer's: the taskbar, Alt+Tab's.
bool LiesOver(HWND w) {
    return IsWindowVisible(w) && (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOPMOST) && !SwitchableOf(w) && !SameText(ExeName(w), L"explorer.exe");
}
bool IsIconWindow(HWND w) { return OfClickedProgram(w) && (IsWindowVisible(w) ? LiesOver(w) : !SwitchableOf(w)); }
bool IsPanel(HWND w) { return IsWindowsPanel(w) || IsClickToDo(w) || IsIconWindow(w); }
bool StaysUnder(HWND w) { return IsPanel(w) || IsSearchWindow(w) || (Asking() && IsAdminQuestion(w)); }
bool g_panel = false;   // the foreground is one of IsPanel's, or was until now, and nothing was done on Start since
HWND g_owner = nullptr;   // the foreground, or what was until now: a hidden IsIconWindow, so a menu's owner
int g_noMenu = 0;         // 0: no menu was seen. Else ticks of kIconTimer since the last one, and 1

struct SearchState {
    bool on = false;          // Windows Search was over Start, and nothing was done on Start since
    RECT at{};                // where its window was last, in pixels
    ULONGLONG openedMs = 0;   // since when another program's window has had the foreground instead
    ULONGLONG backMs = 0;     // when Win went from it, or from a panel, to Start. 0: something was done on Start since
} g_search;

bool FlipFromSearch(HWND w);

// Win has just closed Windows Search or a panel, and now the last app comes forward: Windows' choice, not the user's.
bool BroughtForward(HWND w) { return w == ui::PreviousForeground() && GetTickCount64() - g_search.backMs < kLeftMs; }

// The foreground is another program's: Start goes. But when Windows' question goes, the app from before Start comes forward,
// and only then comes the answer, which decides: it has a moment.
void LostTo(HWND w) {
    if (StaysUnder(w)) return;
    if (BroughtForward(w)) SetTimer(StartLayer()->Hwnd(), kSearchTimer, kSearchMs, nullptr);   // StartForeground takes it back, once WM_ACTIVATE is over
    else if (Asking()) SetTimer(StartLayer()->Hwnd(), kAnswerTimer, kAnswerMs, nullptr);
    else if (!FlipFromSearch(w)) CloseStart(true);
}

void OnSearchTimer() {
    const HWND w = GetForegroundWindow();
    if (!IsSearchWindow(w)) {
        KillTimer(StartLayer()->Hwnd(), kSearchTimer);
        if (!w || ui::IsOurs(w)) g_search.openedMs = 0;
        StartForeground(w);
        return;
    }
    g_search.on = true;   // also after a key from before Search that came late
    GetWindowRect(w, &g_search.at);
}

// A menu's owner shows one, or its program a small window in its place: some draw their menus themselves.
bool ShowsMenu(HWND owner) {
    GUITHREADINFO gi{sizeof gi};
    if (GetGUIThreadInfo(GetWindowThreadProcessId(owner, nullptr), &gi) && (gi.flags & (GUI_INMENUMODE | GUI_POPUPMENUMODE | GUI_SYSTEMMENUMODE))) return true;
    return !EnumWindows([](HWND w, LPARAM) -> BOOL { return !(OfClickedProgram(w) && LiesOver(w)); }, 0);
}

void OnIconTimer() {   // a program's window can have the foreground before it shows what it is: its main window closes Start then
    const HWND w = GetForegroundWindow();
    if (IsIconWindow(w)) {
        if (IsWindowVisible(w)) g_owner = nullptr;
        // Its menu closed, and the owner keeps the foreground: Start takes it, or no key would do anything. After Esc soon, else
        // once nothing has come of what may have been chosen: Windows could refuse the foreground to a window that comes later.
        if (ShowsMenu(w)) {
            g_noMenu = 1;
        } else if (g_noMenu && ++g_noMenu > (GetTickCount64() - LastLeaveKey() < kLeftMs ? 2 : kNoMenuTicks)) {
            g_noMenu = 0;
            if (!ui::Activate(StartLayer()->Hwnd())) return;
            ForgetSearch();                       // a window that comes now was opened by the user
            AllowSetForegroundWindow(ASFW_ANY);   // and may be any program's
            Log("start: an icon's menu closed; back to Start");
        }
        return;
    }
    KillTimer(StartLayer()->Hwnd(), kIconTimer);
    if (OfClickedProgram(w)) StartForeground(w);   // else the hook has told Start
}

void OnAnswerTimer() {   // still another app's: the user went on to it, or Start was refused the foreground after a "No"
    KillTimer(StartLayer()->Hwnd(), kAnswerTimer);
    const HWND w = GetForegroundWindow();
    if (!g_active && w && !ui::IsOurs(w) && !PaneKept() && !StaysUnder(w)) CloseStart(true);
}

bool StartMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);

std::vector<std::wstring> PinnedIds() {
    std::vector<std::wstring> ids;
    for (const TileGroup& g : Layout().groups)
        for (const Tile& t : g.tiles)
            if (t.app != kDesktopTile) ids.push_back(t.app);
    return ids;
}

void ShowPressed(const Target& on, bool down) {   // a group doesn't show it
    if (on.kind == Target::Tile) ui::Press(TileViews()[size_t(on.index)].visual, down);
    else if (on.kind == Target::Row) ui::Press(AppRowViews()[size_t(on.index)].visual, down);
    else if (on.kind == Target::Letter) ui::Press(AppLetters()[size_t(on.index)].visual, down);
    else if (on.kind == Target::Button) ui::Press(Buttons()[size_t(on.index)].visual, down);
}

void Unpress() {
    EndDrag();   // a tile or group still lifted goes back
    KillTimer(StartLayer()->Hwnd(), kDragTimer);
    KillTimer(StartLayer()->Hwnd(), kHoldTimer);
    ShowPressed(g_press.on, false);
    if (g_press.swiping && g_open) EndSwipe(0);   // on to the nearer page; as Start closes, it stays where it is
    g_press = {};
    g_pinch = {};   // the picture stays as the fingers left it: Start closes, or the caller moves it on
    if (std::exchange(g_appsDue, false)) PostMessageW(g_app, kAppsMessage, 0, 0);   // later: the caller may still use a tile's number
}

void CloseOverTiles() {
    CloseMenu(true);   // its tile moves away
    SaveNameBox();   // so does its group (Ctrl + wheel, under the box): as a tap elsewhere
    DropFocus();   // Enter must not start a tile that has gone from the screen
}

// What every way out of the normal view ends first: the button, the wheel and the keys (Zoom), a pinch, and the arrows and
// keys that turn the page.
void LeaveTiles() {
    Unpress();
    CloseOverTiles();
}

void Zoom(bool out, int to = -1) {   // in: to that group or letter, or to where the page was scrolled before
    if (out == SmallView() && !g_pinch.on) return;   // there already, or on its way
    TurnPage(OnAppsPage());   // a finger may have been turning it
    LeaveTiles();
    if (OnAppsPage()) ShowLetters(out, to);
    else if (out) ZoomStartOut();
    else ZoomStartIn(to);
}

void GoToPage(bool apps) {   // the arrows and the keys, from wherever the pages are
    if (ZoomedOut() || g_pinch.on) Zoom(false);   // both at once
    else LeaveTiles();
    TurnPage(apps);
}

// The finger of g_press turns the page from here on: its pan is upright, or it stopped a page on its way.
void TakePage() {
    g_press.swiping = true;
    BeginSwipe();
}

void FinishPinch(UINT32 lifted) {   // the view settles; the other finger does nothing until it lifts too
    const UINT32 other = lifted == g_press.id ? g_pinch.id : g_press.id;
    EndPinch();
    Unpress();
    g_press.down = g_press.held = true;
    g_press.id = other;
}

// What every closing changes at once. What moves is the caller's; so is running the result, which hides the layer
// unless Start has opened again.
std::function<void()> Leave(bool animate) {
    ResetStartCorner();
    g_open = false;
    g_active = false;
    SeeLiveTiles(g_app, false);
    KillTimer(StartLayer()->Hwnd(), kAnswerTimer);
    KillTimer(StartLayer()->Hwnd(), kSearchTimer);
    KillTimer(StartLayer()->Hwnd(), kIconTimer);
    g_search = {};
    g_panel = false;
    g_owner = nullptr;
    g_noMenu = 0;
    Unpress();
    CloseMenu(animate);
    CloseNameBox();   // nothing is saved
    ui::SetForegroundHome(nullptr);
    return [generation = ++g_generation] {
        if (generation == g_generation) StartLayer()->Hide();
    };
}

// `app`, one of `apps`, starts, or its `window` comes forward: what was tapped, or a part of it, turns into its splash.
// `at` is where that is, with the page scrolled to the start, and `face` its drawing. The last two are as OpenSplash's.
void OpenApp(const App& app, const std::shared_ptr<const std::vector<App>>& apps, HWND window, D2D1_RECT_F at,
             const wuc::SpriteVisual& tapped, const wuc::SpriteVisual& face,
             const std::function<void(HWND splash, WPARAM launch)>& open = nullptr, uint32_t faceColor = 0) {
    const auto hide = Leave(true);
    DropFocus();   // a row's frame would stay without it
    ExitTiles();
    if (tapped) tapped.IsVisible(false);   // the splash's card takes its place
    const float scrolled = ui::Snap(PageScroller().Position(), StartMon().scale);
    OpenSplash(StartMonitor(), app, apps, window, {at.left - scrolled, at.top, at.right - scrolled, at.bottom}, face,
               hide, open, faceColor, true);   // Start's background stays until the card covers it
}

// What was opened from Windows Search comes up under Start: its app's logo turns into its splash from where Search was, and
// covers that. No: Search wasn't it, or the window is no known app's.
bool FlipFromSearch(HWND w) {
    if (!g_search.on) return false;
    const auto apps = Apps();
    w = GetAncestor(w, GA_ROOT);   // a Store app's own window lies in a frame
    const App* app = AppOfWindow(w, *apps);
    if (!app) {   // Windows' own on the way from one to the other, or a Store app's frame that has no app yet
        const ULONGLONG now = GetTickCount64();
        if (!g_search.openedMs) g_search.openedMs = now;
        if (now - g_search.openedMs >= kNamelessLimitMs) {
            Log("start: after Windows Search came a window of no known app");
            return false;
        }
        SetTimer(StartLayer()->Hwnd(), kSearchTimer, kSearchMs, nullptr);
        return true;
    }
    Log("start: %ls came up from Windows Search", app->name.c_str());
    D2D1_RECT_F at = LogoPlace(*StartLayer(), g_search.at, StartMon());
    at.left += PageScroller().Position();
    at.right += PageScroller().Position();
    NoteAppOpened(app->id);
    OpenApp(*app, apps, w, at, nullptr, AppPlate(*app), [](HWND, WPARAM) {},
            app->tileColor ? app->tileColor : CurrentSettings().startAccent);
    return true;
}

void InvokeRow(int i, bool newWindow = false) {
    const AppRow row = AppRowViews()[size_t(i)];
    const auto apps = Apps();
    if (const App* app = FindApp(*apps, row.app)) OpenApp(*app, apps, newWindow ? nullptr : FindAppWindow(*app, *apps), row.plate, row.visual, AppPlate(*app));
    else Log("start: %ls isn't installed any more", row.app.c_str());   // the new list takes its row away
}

void InvokeTile(int i, bool newWindow = false, bool mayClear = true) {
    if (i < 0 || size_t(i) >= TileViews().size()) return;
    const TileView tile = TileViews()[size_t(i)];
    const HMONITOR m = StartMonitor();
    const auto apps = Apps();
    const App* app = tile.app == kDesktopTile ? nullptr : FindApp(*apps, tile.app);
    if (app) {   // it starts, or its window comes forward: its tile becomes its splash
        newWindow = newWindow || Layout().groups[tile.ref.group].tiles[tile.ref.tile].newWindow;
        if (mayClear && CurrentSettings().clearNotesOnOpen) {   // the tile flips as it is: OnNotes comes later
            std::vector<uint32_t> ids;
            for (const Note& n : TileNotes(i)) ids.push_back(n.id);
            RemoveNotes(std::move(ids));
        }
        OpenApp(*app, apps, newWindow ? nullptr : FindAppWindow(*app, *apps), tile.rect, tile.visual, FlatTile(i));
        return;
    }
    CloseStart(true);
    if (tile.app == kDesktopTile) Do(Action::Desktop, m);
    else Log("start: %ls isn't installed any more", tile.app.c_str());
}

Target TargetAt(D2D1_POINT_2F p, bool right) {   // `right`: for a menu, which a button doesn't have
    if (const int i = right ? -1 : ButtonAt(p); i >= 0) return {Target::Button, i};
    // The view is still on its way: the second tap of a double tap on a group would start an app.
    if (ZoomMoving() || PageMoving()) return {};
    if (OnAppsPage()) {
        if (LettersMoving()) return {};
        if (LettersShown()) {
            const int i = right ? -1 : LetterAt(p);
            return i >= 0 ? Target{Target::Letter, i} : Target{};
        }
        const int i = AppRowAt(p);
        return i >= 0 ? Target{Target::Row, i} : Target{};
    }
    if (const int i = ZoomedOut() ? -1 : TileAt(p); i >= 0) return {Target::Tile, i};
    if (const int i = GroupAt(p); i >= 0) return {Target::Group, i};
    return {};
}

bool StillAt(const Target& on, D2D1_POINT_2F p) {   // what was pressed is still what lies at p
    switch (on.kind) {
    case Target::Tile: return TileAt(p) == on.index;
    case Target::Group: return GroupAt(p) == on.index;
    case Target::Button: return ButtonAt(p) == on.index;
    case Target::Row: return AppRowAt(p) == on.index;
    case Target::Letter: return LetterAt(p) == on.index;
    case Target::Nothing: break;
    }
    return false;
}

void OpenItsMenu(const Target& on) {
    if (on.kind == Target::Tile) OpenTileMenu(on.index, false);
    else if (on.kind == Target::Row) OpenAppMenu(on.index, false);
    else if (on.kind == Target::Group) OpenGroupMenu(on.index);
}

// Not a group by its name in the normal view.
bool CanLift() { return g_press.on.kind == Target::Tile || (g_press.on.kind == Target::Group && ZoomedOut()); }

void OnHold() {   // a finger or pen has been down for kHoldMs, maybe
    KillTimer(StartLayer()->Hwnd(), kHoldTimer);
    if (!g_press.down || g_press.held || g_press.panning) return;
    if (g_press.on.kind == Target::Nothing) return;
    // No menu if the bar, a pane or the switcher came up over it meanwhile, or the finger isn't on its tile, group or row any
    // more. The press ends then: this late, lifting never launches.
    POINTER_INFO pi{};
    const bool down = GetPointerInfo(g_press.id, &pi) && (pi.pointerFlags & POINTER_FLAG_INCONTACT);
    const D2D1_POINT_2F p = StartLayer()->ToDip(pi.ptPixelLocation);
    if (CharmsShowing() || SwitcherOpen() || !down || std::hypot(p.x - g_press.at.x, p.y - g_press.at.y) >= look::kTapSlop || !StillAt(g_press.on, p)) {
        Unpress();
        return;
    }
    ShowPressed(g_press.on, false);
    g_press.held = true;
    g_press.at = p;   // a drag counts from here
    OpenItsMenu(g_press.on);
}

void Lift(D2D1_POINT_2F p) {   // the pressed tile or group comes along with the pointer from here on
    const Target on = std::exchange(g_press.on, {});
    g_press.held = true;   // also when the drag ends before the press does (Esc, a rebuild)
    if (on.kind == Target::Tile) BeginDrag(on.index, g_press.at, p);
    else BeginGroupDrag(on.index, g_press.at, p);
    SetTimer(StartLayer()->Hwnd(), kDragTimer, kDragTickMs, nullptr);
}

void OnDragTimer() {
    if (!Dragging()) {
        KillTimer(StartLayer()->Hwnd(), kDragTimer);
        return;
    }
    POINTER_INFO pi{};
    const bool gone = GetPointerInfo(g_press.id, &pi) ? !(pi.pointerFlags & POINTER_FLAG_INCONTACT)
                                                      : GetLastError() == ERROR_INVALID_PARAMETER;   // no such pointer any more
    if (gone) Unpress();   // its release never came
    else DragTick();
}

// A second finger, at `p`, while the one of g_press, now at `first`, is down: a press, a hold or a pan becomes a pinch, also
// when one of them lies on a button. So two fingers never open or press anything.
void OnSecondFinger(UINT32 id, D2D1_POINT_2F p, D2D1_POINT_2F first) {
    if (g_pinch.on || Dragging()) return;   // a third one; or a tile or group is on its way
    if (g_press.held && g_press.on.kind == Target::Nothing) return;   // that press is over: it was a pinch or a drag
    if (g_press.swiping && g_press.panning) return;   // the page stays the first finger's
    const UINT32 one = g_press.id;
    TurnPage(OnAppsPage());   // the first finger may have stopped it on its way here
    LeaveTiles();   // also the menu of a hold
    g_press.down = true;
    g_press.id = one;
    g_press.at = first;
    g_pinch = {true, id, p};
    OnAppsPage() ? BeginLettersPinch(first, p) : BeginPinch(first, p);
}

bool OnPointer(UINT msg, WPARAM wp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const D2D1_POINT_2F p = info ? StartLayer()->ToDip(pi.ptPixelLocation) : D2D1_POINT_2F{};
    const bool finger = pi.pointerType == PT_TOUCH || pi.pointerType == PT_PEN;
    if (g_pinch.on && msg != WM_POINTERDOWN && (id == g_press.id || id == g_pinch.id)) {
        if (info && msg != WM_POINTERCAPTURECHANGED && !IS_POINTER_CANCELED_WPARAM(wp)) {
            (id == g_press.id ? g_press.at : g_pinch.at) = p;
            OnAppsPage() ? LettersPinchTo(g_press.at, g_pinch.at) : PinchTo(g_press.at, g_pinch.at);
        }
        if (msg != WM_POINTERUPDATE || (info && !(pi.pointerFlags & POINTER_FLAG_INCONTACT))) FinishPinch(id);
        return true;
    }
    switch (msg) {
    case WM_POINTERDOWN: {
        CloseCharms(true);   // a press outside the bar, pane or menu closes it (spec 9.4); Start is ours, so they don't see it themselves
        CloseSwitcher(true);
        if (SaveNameBox()) {   // a press beside the name box only closes it: what lies there does nothing
            if (!g_press.down) g_press.down = g_press.held = true, g_press.id = id;
            return true;
        }
        const bool right = !IS_POINTER_FIRSTBUTTON_WPARAM(wp);
        if (!info || (right && !IS_POINTER_SECONDBUTTON_WPARAM(wp))) return true;   // the middle button does nothing
        if (g_press.down) {   // a second finger; or the first one's release never came (the rule edges.cpp has)
            POINTER_INFO old{};
            if (id != g_press.id && GetPointerInfo(g_press.id, &old) && (old.pointerFlags & POINTER_FLAG_INCONTACT)) {
                if (pi.pointerType == PT_TOUCH && old.pointerType == PT_TOUCH) OnSecondFinger(id, p, StartLayer()->ToDip(old.ptPixelLocation));
                return true;
            }
            if (g_pinch.on) EndPinch();
            Unpress();
        }
        bool secondTap = false;   // of a double tap on a menu's item: it can scroll or turn the page, but has nothing under it
        if (MenuClosedBy(StartLayer()->Hwnd(), pi.ptPixelLocation, &secondTap) && !secondTap) {   // nor does one beside a menu of Start's do more than close that
            g_press.down = g_press.held = true;
            g_press.id = id;
            return true;
        }
        g_press = {true, id, p, PageScroller().Position(), false, secondTap ? Target{} : TargetAt(p, right), right};
        if (g_press.on.kind == Target::Button) {
            ShowPressed(g_press.on, true);
            return true;
        }
        DropFocus();   // the pointer takes over from the keyboard
        if (finger) {
            Scroller& scroller = PageScroller();
            if (GetTickCount64() - scroller.MovedMs() < 100) g_press.on = {};   // still coasting: this touch only stops the page [C]
            scroller.ScrollTo(scroller.Position());   // a finger going down stops the inertia [C]
            if (!right && !ZoomedOut() && PageMoving()) TakePage();   // and a page on its way
            g_velocity.Reset();
            g_velocityY.Reset();
            g_velocity.Add(p.x, pi.dwTime);
            g_velocityY.Add(p.y, pi.dwTime);
        }
        if (g_press.on.kind == Target::Nothing) return true;
        ShowPressed(g_press.on, true);
        if (g_press.on.kind == Target::Letter) return true;   // it has no menu: held long, it is still a tap
        if (finger && !right) SetTimer(StartLayer()->Hwnd(), kHoldTimer, look::kHoldMs, nullptr);
        return true;
    }
    case WM_POINTERUPDATE: {
        if (!g_press.down || id != g_press.id || !info) return false;
        // No release of its own will come: it never came, or the mouse's button was let go while another is held.
        if (!(pi.pointerFlags & POINTER_FLAG_INCONTACT) ||
            (!finger && !(g_press.right ? IS_POINTER_SECONDBUTTON_WPARAM(wp) : IS_POINTER_FIRSTBUTTON_WPARAM(wp)))) {
            Unpress();
            return true;
        }
        if (Dragging()) {
            DragTo(p);
            return true;
        }
        const float moved = std::hypot(p.x - g_press.at.x, p.y - g_press.at.y);
        if (g_press.held) {   // from the menu it opened on to a drag
            if (!CanLift() || moved < look::kTapSlop) return true;
            if (g_active || CharmsShowing() || SwitcherOpen() || NameBoxOpen()) {   // the open menu has the foreground: it has been used, or closed
                g_press.on = {};
                return true;
            }
            CloseMenu(true);
            Lift(p);
            return true;
        }
        if (!finger) {   // the mouse doesn't drag-scroll [C]
            if (CanLift() && !g_press.right && moved >= kMouseSlop) Lift(p);
            return true;
        }
        if (g_press.on.kind == Target::Button || g_press.right) return true;   // nor does a press on a button, or for a menu
        g_velocity.Add(p.x, pi.dwTime);
        g_velocityY.Add(p.y, pi.dwTime);
        if (!g_press.panning && moved >= look::kTapSlop) {
            g_press.panning = true;
            if (!g_press.swiping && !ZoomedOut() && std::abs(p.y - g_press.at.y) > std::abs(p.x - g_press.at.x)) {
                CloseOverTiles();   // the keyboard can have opened one, or its frame, since the finger went down
                TakePage();
            }
            g_press.at = p;   // pan from here, so the page doesn't jump by the slop
            KillTimer(StartLayer()->Hwnd(), kHoldTimer);
            ShowPressed(g_press.on, false);
            g_press.on = {};
        }
        if (!g_press.panning || ZoomedOut()) return true;
        if (g_press.swiping) SwipeTo(g_press.at.y - p.y);
        else if (!LettersShown()) PageScroller().ScrollTo(g_press.startPosition - (p.x - g_press.at.x));
        return true;
    }
    case WM_POINTERUP: {
        if (!g_press.down || id != g_press.id) return true;   // handled too, or Windows could make a right click of it
        if (Dragging() && info && !IS_POINTER_CANCELED_WPARAM(wp)) DropDragged(p);
        const PressState press = g_press;
        if (press.swiping && press.panning && info && !IS_POINTER_CANCELED_WPARAM(wp)) {   // else Unpress ends it
            SwipeTo(press.at.y - p.y);
            g_velocityY.Add(p.y, pi.dwTime);
            EndSwipe(-g_velocityY.Velocity());
        }
        Unpress();
        if (IS_POINTER_CANCELED_WPARAM(wp) || press.held || press.swiping) return true;   // no tap, no fling; a hold's menu stays open
        if (press.right) {
            if (info && StillAt(press.on, p)) OpenItsMenu(press.on);
            return true;
        }
        // A finger or pen can lift past the slop with no update having reported it.
        const bool moved = finger && std::hypot(p.x - press.at.x, p.y - press.at.y) >= look::kTapSlop;
        if (press.panning) {
            if (SmallView()) return true;   // it doesn't scroll
            if (info) g_velocity.Add(p.x, pi.dwTime);   // a finger that stopped before lifting doesn't fling
            PageScroller().ScrollBy(-g_velocity.Velocity());   // the fling
        } else if (!info || !StillAt(press.on, p)) {
            return true;
        } else if (press.on.kind == Target::Button) {
            const auto invoke = Buttons()[size_t(press.on.index)].invoke;   // a copy: invoking may rebuild Buttons()
            invoke();
        } else if (press.on.kind == Target::Tile && !moved) {
            InvokeTile(press.on.index);
        } else if (press.on.kind == Target::Row && !moved) {
            InvokeRow(press.on.index);
        } else if (((press.on.kind == Target::Group && ZoomedOut()) || press.on.kind == Target::Letter) && !moved) {   // on a name: nothing
            Zoom(false, press.on.index);
        }
        return true;
    }
    case WM_POINTERCAPTURECHANGED:
        if (g_press.down && id == g_press.id) Unpress();
        return true;
    }
    return false;
}

void OnWheel(UINT msg, WPARAM wp, LPARAM lp) {   // WM_POINTERWHEEL / HWHEEL (and the WM_MOUSE* ones, in case)
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);
    const bool pointer = msg == WM_POINTERWHEEL || msg == WM_POINTERHWHEEL, upright = msg == WM_POINTERWHEEL || msg == WM_MOUSEWHEEL;
    // A touchpad's pinch comes as Ctrl + wheel, maybe only marked so, without the key being down.
    POINTER_INFO pi{};
    const bool marked = pointer ? GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi) && (pi.dwKeyStates & POINTER_MOD_CTRL)
                                : (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0;
    if (upright && (marked || GetKeyState(VK_CONTROL) < 0)) {
        if (delta < 0) Zoom(true);
        else if (delta > 0) Zoom(false, OnAppsPage() ? -1 : GroupAt(StartLayer()->ToDip({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)})));
        return;
    }
    if (SmallView() || g_pinch.on) return;
    CloseOverTiles();
    const float sign = upright ? -1.0f : 1.0f;   // wheel down, tilt right: right
    if (delta % WHEEL_DELTA == 0)
        PageScroller().ScrollBy(sign * float(delta / WHEEL_DELTA) * kWheelVelocity);
    else
        PageScroller().ScrollStep(sign * float(delta) * look::kTouchpadDip);   // a touchpad's fine steps
}

void OnAdminOver(AdminResult result, LPARAM request) {   // Windows has its answer, or didn't ask
    if (!Asking() || request != g_asked.request) return;   // it had counted as lost: Start and a newer one go on
    const Asked app = std::exchange(g_asked, {});
    if (result == AdminResult::Started) {
        NoteAppOpened(app.id);
        CloseStart(true);   // also one that was closed and opened again meanwhile: the "Yes" was the user's last word
        return;
    }
    if (result == AdminResult::Failed) NotifyStart((L"Windows couldn't start " + app.name + L" as administrator.").c_str(), L"Start");
    if (g_open && !ui::IsOurs(GetForegroundWindow()))
        ui::Activate(StartLayer()->Hwnd());   // Start is as it was, so it has the keyboard, also if the question kept that
}

void OnLocated(bool found, size_t request) {
    if (request >= g_located.size()) return;
    const Located& app = g_located[request];
    const auto open = [&](HWND splash, WPARAM launch) { ShowInFolder(app.file, StartLayer()->Hwnd(), LPARAM(request), splash, launch); };
    if (!found) NotifyStart((L"metro11 couldn't show where " + app.name + L" is. Its file may be gone.").c_str(), L"Start");
    else if (app.generation == g_generation) OpenBehindFlip(app.id, app.tile, L"Microsoft.Windows.Explorer", open);
    else open(nullptr, 0);   // Start has closed since; one opened again stays
}

bool StartMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    const bool key = (msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && !(HIWORD(lp) & KF_REPEAT);
    if (key || msg == WM_POINTERDOWN) ForgetSearch();
    if (TypingMessage(msg, wp)) return true;   // also once Start has closed: the rest of the word may still be coming
    if (msg == kAdminMessage) {   // Start can have closed meanwhile
        OnAdminOver(AdminResult(wp), lp);
        return true;
    }
    if (msg == kFolderMessage) {
        OnLocated(wp != 0, size_t(lp));
        return true;
    }
    if (!StartLayer() || !g_open) return false;
    switch (msg) {
    case WM_CHAR:   // not Space, which starts the framed tile, nor a repeat: maybe a key still held from before Start
        if (wp <= L' ' || wp == 0x7F || (HIWORD(lp) & KF_REPEAT)) return true;
        if (g_press.down || CharmsShowing() || SwitcherOpen() || NameBoxOpen()) SkipWord();   // a pan, pinch or drag is a press too
        else TypeToSearch(StartLayer()->Hwnd(), wchar_t(wp));
        return true;
    case WM_KEYDOWN: {
        const bool repeat = (HIWORD(lp) & KF_REPEAT) != 0;   // maybe a key still held from the tile's menu: it does nothing more here
        if (Dragging()) {   // Esc ends just the drag; the other keys do nothing
            if (wp == VK_ESCAPE) EndDrag();
            return wp == VK_ESCAPE;
        }
        const bool zoomed = SmallView() || g_pinch.on;
        if (wp == VK_ESCAPE && !repeat && zoomed) {
            Zoom(false);
            return true;
        }
        if (GetKeyState(VK_CONTROL) < 0 && (wp == VK_OEM_MINUS || wp == VK_SUBTRACT || wp == VK_OEM_PLUS || wp == VK_ADD)) {
            Zoom(wp == VK_OEM_MINUS || wp == VK_SUBTRACT);
            return true;
        }
        if (GetKeyState(VK_CONTROL) < 0 && wp == VK_TAB) {
            if (!repeat) GoToPage(!OnAppsPage());
            return true;
        }
        if (wp == VK_ESCAPE && !repeat && OnAppsPage()) {
            GoToPage(false);
            return true;
        }
        if (wp == VK_ESCAPE && !repeat) {   // back to the last app [C]
            StartToggle(StartMonitor());
            return true;
        }
        if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN) {
            if (!zoomed && !ZoomMoving() && !PageMoving() && !LettersMoving()) MoveFocus(wp == VK_LEFT ? Way::Left : wp == VK_RIGHT ? Way::Right : wp == VK_UP ? Way::Up : Way::Down);
            return true;
        }
        if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0 && !repeat) {
            OnAppsPage() ? InvokeRow(g_focus) : InvokeTile(g_focus);
            return true;
        }
        return false;
    }
    case WM_CONTEXTMENU:   // the Menu key or Shift+F10 (-1); a right click is handled in OnPointer
        if (lp == -1 && g_focus >= 0 && !Dragging()) OnAppsPage() ? OpenAppMenu(g_focus, true) : OpenTileMenu(g_focus, true);
        return true;
    case WM_TIMER:
        if (wp == kHoldTimer) OnHold();
        else if (wp == kDragTimer) OnDragTimer();
        else if (wp == kAnswerTimer) OnAnswerTimer();
        else if (wp == kSearchTimer) OnSearchTimer();
        else if (wp == kIconTimer) OnIconTimer();
        else return false;
        return true;
    case WM_ACTIVATE: {   // another app came forward (Alt+Tab, Windows' Start, a click on the taskbar): Start goes
        g_active = LOWORD(wp) != WA_INACTIVE;
        const HWND front = GetForegroundWindow();   // null while the foreground is on its way: StartForeground hears where to
        if (!g_active && !ui::IsOurs(reinterpret_cast<HWND>(lp)) && front) LostTo(front);
        return false;
    }
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        return OnPointer(msg, wp);
    case WM_POINTERWHEEL:
    case WM_POINTERHWHEEL:
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        if (!Dragging()) OnWheel(msg, wp, lp);
        return true;
    }
    return false;
}

void Build(HMONITOR m) {
    EndDrag();   // its tile's or group's visual goes
    if (g_pinch.on) FinishPinch(g_pinch.id);
    if (!OnAppsPage()) DropFocus();   // its tile's visual goes; the rows stay, and PrepareRows sees to theirs
    ShowPressed(g_press.on, false);   // a row's visual stays
    g_press.on = {};   // a press caught by a rebuild launches nothing; a pan carries on
    g_newShown = NewAppCount();
    BuildView(m, StartMessage, [] { Zoom(true); }, GoToPage);
}
}   // namespace

void WarmStart(HWND app) {
    g_app = app;
    WarmStartBackground(app);
    g_firstRun = !LoadStartLayout();
    RefreshStartApps();
    LoadAccount(app);
}

void RefreshStartApps() { RefreshApps(g_app, PinnedIds()); }

bool ImportStartLayout(StartLayout layout) {
    if (!ReplaceLayout(std::move(layout))) return false;
    g_firstRun = false;   // its pins would replace the imported ones
    RefreshStartApps();   // its icons first; if a refresh is running, that one brings them with all the others
    Log("start: a layout imported");
    return true;
}

void OnAppsChanged() {
    if (g_open && g_press.down) {   // drawing the tiles again would stall what a finger does, and end a drag. Unpress asks again
        g_appsDue = true;
        return;
    }
    const auto apps = Apps();
    if (g_firstRun && !apps->empty()) {
        Layout() = FirstRunPins(*apps);
        g_firstRun = false;
        SaveStartLayout();
        Log("start: first run, %zu tiles pinned", Layout().groups[0].tiles.size());
        RedrawStart();   // if it is open; the running refresh brings the icons
        return;
    }
    // Every opening asks for a fresh list, which arrives about a second later. Redraw only if a pinned tile changed, so
    // a press carries on.
    const auto same = [&](const std::wstring& id) {
        const App *was = FindApp(*DrawnApps(), id), *now = FindApp(*apps, id);
        if (!was || !now) return was == now;
        return was->name == now->name && was->tileColor == now->tileColor && was->icon == now->icon;
    };
    if (!g_open) return;
    const std::vector<std::wstring> ids = PinnedIds();
    if (NewAppCount() == g_newShown && std::all_of(ids.begin(), ids.end(), same)) PrepareRows();
    else RedrawStart();
}

void RedrawStart() {
    if (!g_open) return;
    const std::vector<TileView> before = TileViews();
    const int focus = g_focus;
    Build(StartMonitor());
    ScrollStep(0);   // it stays exactly where it is, within the new end
    if (!OnAppsPage()) {
        g_focus = SameTile(before, focus, TileViews());
        ShowFocus(false);   // it stays scrolled where it was
    }
    PrepareRows();
}

void SortAllApps(bool byDate) {
    ChangeSettings([byDate](Settings& s) { s.appsByDate = byDate; });
    DropFocus();
    AppsScroller().ScrollHome();
    RedrawStart();   // the button says the order
}

namespace {
int ShownTile(TileRef tile) {   // an index in TileViews(); -1: it isn't there any more
    const auto& all = TileViews();
    const auto at = std::find_if(all.begin(), all.end(), [tile](const TileView& t) { return t.ref == tile; });
    return at == all.end() ? -1 : int(at - all.begin());
}
}   // namespace

void OpenTile(TileRef tile) { InvokeTile(ShownTile(tile), false, false); }

void OpenNewWindow(const std::wstring& app, std::optional<TileRef> tile) {
    if (tile) return InvokeTile(ShownTile(*tile), true);
    const auto& all = AppRowViews();
    const auto at = std::find_if(all.begin(), all.end(), [&app](const AppRow& r) { return r.app == app; });
    if (at != all.end()) InvokeRow(int(at - all.begin()), true);
}

void OpenBehindFlip(const std::wstring& id, std::optional<TileRef> tile, const wchar_t* by,
                    const std::function<void(HWND splash, WPARAM launch)>& open) {
    const auto apps = Apps();
    const App *app = FindApp(*apps, id), *opener = FindApp(*apps, by);
    // Whether the screen still shows it, at the middle of what is on the screen of `at`: after a slow look-up the page can have
    // turned, scrolled or zoomed. Under a pinch, or with a tile on its way, nothing is where it is at rest.
    const auto shows = [](Target::Kind kind, size_t i, const D2D1_RECT_F& at) {
        if (g_pinch.on || Dragging()) return false;
        const float scrolled = PageScroller().Position(), left = std::max(at.left - scrolled, 0.0f);
        const Target on = TargetAt({(left + std::min(at.right - scrolled, StartMon().w)) / 2, (at.top + at.bottom) / 2}, true);
        return on.kind == kind && on.index == int(i);
    };
    const auto flip = [&](D2D1_RECT_F at, const wuc::SpriteVisual& chosen, const wuc::SpriteVisual& face) {
        CloseCharms(true);   // as a tap on it does
        CloseSwitcher(true);
        OpenApp(*opener, apps, nullptr, at, chosen, face, open, app->tileColor ? app->tileColor : CurrentSettings().startAccent);
    };
    if (app && opener && tile) {
        for (size_t i = 0; i < TileViews().size(); ++i) {
            const TileView t = TileViews()[i];
            if (t.ref == *tile && t.app == id && shows(Target::Tile, i, t.rect)) return flip(t.rect, t.visual, FlatTile(int(i)));
        }
    } else if (app && opener) {
        for (size_t i = 0; i < AppRowViews().size(); ++i) {
            const AppRow r = AppRowViews()[i];
            if (r.app == id && shows(Target::Row, i, r.rect)) return flip(r.plate, r.visual, AppPlate(*app));
        }
    }
    open(nullptr, 0);
    CloseStart(true);
}

void ShowAppFolder(const App& app, std::optional<TileRef> tile) {
    g_located.push_back({app.id, app.name, app.exe, tile, g_generation});
    FindFile(app.exe, StartLayer()->Hwnd(), LPARAM(g_located.size() - 1));
}

void RunAppAsAdmin(const App& app) {
    if (Asking()) {   // on a PC that doesn't dim the screen the user can get here; Windows' question lies over Start
        Log("start: %ls not started as administrator: an earlier question is still open", app.name.c_str());
        NotifyStart((L"Windows is still asking about " + g_asked.name + L". Answer that first, then try " + app.name + L" again.").c_str(), L"Start");
        return;
    }
    static LPARAM last = 0;
    g_asked = {app.id, app.name, ++last, GetTickCount64()};
    RunAsAdmin(app, StartLayer()->Hwnd(), last);
}

void RelayoutStart() {
    if (!g_open) return;
    SetStartMonitor(MonitorFromWindow(StartLayer()->Hwnd(), MONITOR_DEFAULTTONEAREST));
    SaveNameBox();   // as a tap elsewhere: its place was the old display's
    RedrawStart();
    StartLayer()->Place(StartMonitor(), {0, 0, StartMon().w, StartMon().h}, ui::StartScale());
    if (!g_press.swiping) return;   // the finger on the page is somewhere else on it now: it does nothing more until it lifts
    const UINT32 id = g_press.id;
    Unpress();
    g_press.down = g_press.held = true;
    g_press.id = id;
}

void OpenStart(HMONITOR m) {
    ResetStartCorner();
    if (g_open) return;
    ForgetSkippedWord();
    const auto start = std::chrono::steady_clock::now();
    ui::SetForegroundHome(nullptr);   // a splash's: an app that came forward under it is the one to remember
    ui::RememberForeground();
    // The tray's menu took it from the last app, or Windows Search or a panel did, which goes now.
    if (GetForegroundWindow() == g_app || StaysUnder(ui::PreviousForeground())) ui::SetPreviousForeground(WindowInFront());
    CloseCharms(true);   // the bar or pane gives way (the Start charm opens Start)
    ResetZoom();
    ResetPage();
    Build(m);
    ++g_generation;
    StartLayer()->Place(m, {0, 0, StartMon().w, StartMon().h}, ui::StartScale());
    ScrollHome();   // Start reopens scrolled to the start [C]
    EnterView();
    const bool keyboard = StartLayer()->Show(true);
    g_active = keyboard;   // its WM_ACTIVATE came before g_open, so StartMessage skipped it
    ui::SetForegroundHome(StartLayer()->Hwnd());
    CloseSwitcher(true);   // only now: it would give the foreground back to the app first
    RaiseEdges();
    g_open = true;
    CloseSplash(false);   // now that Start covers it: hidden with the foreground, it would let an app come forward
    SeeLiveTiles(g_app, true);
    PrepareAppsPage();
    RefreshStartApps();   // fresh for the next opening
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    Log("start: open in %.1f ms%s", ms, keyboard ? "" : "; Windows refused it the keyboard");
}

void CloseStart(bool animate) {
    if (!animate) CloseSplash(false);   // everything of Start's goes, also when only a splash is left of it
    if (!g_open) {
        if (!animate && StartLayer()) {   // it may still be animating out
            ++g_generation;
            StartLayer()->Hide();
        }
        return;
    }
    const auto hide = Leave(animate);
    if (!animate) {
        hide();
        return;
    }
    ui::Then(
        [] {
            ExitTiles();
            ui::Animate(StartBackground(), L"Opacity", 1, 0, motion::kStartExitBackgroundDelayMs, motion::kStartExitBackgroundMs, true);
        },
        hide);
}

bool StartOpen() { return g_open; }
bool StartPressed() { return g_press.down; }

void StartToggle(HMONITOR monitor) {
    if (!g_open) return OpenStart(monitor);
    CloseSwitcher(true);
    CloseStart(true);
    if (!OnScreen(ui::PreviousForeground())) ui::SetPreviousForeground(WindowInFront());   // it has gone since, like a launcher or Task View
    ui::RestoreForeground();
}

void StartKey() {
    const HWND front = GetForegroundWindow();
    const bool under = StaysUnder(front);   // Windows Search or a panel is in front: it goes as Start takes the foreground
    if (under) {
        ForgetSearch();
        g_search.backMs = GetTickCount64();
    }
    const char* did = "";
    if (ExeName(front) == L"LockApp.exe") {
        did = "nothing: the screen is locked";
    } else if (IsWindowsStart(front)) {
        did = SendKeys({VK_LWIN}) ? "Windows' Start closed" : "Windows' Start stays open";
    } else if (g_open && under) {
        CloseCharms(true);   // a pane under Windows' panel
        did = ui::Activate(StartLayer()->Hwnd()) ? "back to Start, from Windows Search or a panel" : "Windows refused to go back to Start";
    } else {
        StartToggle(MonitorFromWindow(front == g_app ? WindowInFront() : front, MONITOR_DEFAULTTOPRIMARY));   // g_app: hidden, after the tray's menu
        CloseCharms(true);   // over a Start that has closed: as the Start charm does
        did = g_open ? "Start opened" : "Start closed";
    }
    Log("keys: Win: %s", did);
}

void StartLostForeground() { StartForeground(GetForegroundWindow()); }   // null while it is on its way: the hook says where to

void ForgetSearch() {
    g_search.on = false;
    g_search.backMs = 0;
    g_panel = false;
    EndSearchFlip();
}

// Start that Windows refused the foreground, or under a pane or the name box, gets no WM_ACTIVATE; or it came too early to tell.
void StartForeground(HWND w) {
    if (!w || !g_open) return;
    const bool icons = IsIconWindow(w);   // asked once: it can be shown between two looks
    const bool panel = std::exchange(g_panel, icons || IsWindowsPanel(w) || IsClickToDo(w));   // it had the foreground until now
    const HWND owner = std::exchange(g_owner, icons && !IsWindowVisible(w) ? w : nullptr);
    if (icons) SetTimer(StartLayer()->Hwnd(), kIconTimer, kSearchMs, nullptr);
    else g_noMenu = 0;   // not from one of them to the next: a menu can have the foreground itself, and give it back to its owner
    if (IsSearchWindow(w)) {
        g_search = {.on = true};
        GetWindowRect(w, &g_search.at);
        SetTimer(StartLayer()->Hwnd(), kSearchTimer, kSearchMs, nullptr);
        return;
    }
    if (g_active || ui::IsOurs(w) || PaneKept() || g_panel) return;
    // As Search or a panel closes with nothing opened, Windows brings some window forward, mostly the one from before Start: its
    // choice, not the user's, so Start takes over again. Unless it is the clicked icon's program's, opened from its menu, or that
    // menu's hidden owner is still there: Windows had no reason to pick another window, so the user has opened this one.
    // ponytail: also if the user went on to that very app: searched for it, tapped its notification (in Notification Center, or a
    // banner that had the foreground), or opened something in it from Click to Do. A later look at its window could tell them apart.
    if (BroughtForward(w) || ((g_search.on || panel) && !OfClickedProgram(w) && !IsWindow(owner) && (w == ui::PreviousForeground() || GetTickCount64() - LastLeaveKey() < kLeftMs))) {
        Log("start: %s closed; back to Start", panel ? "Windows' panel" : g_search.on ? "Windows Search" : "Windows Search or a panel");
        ui::Activate(StartLayer()->Hwnd());
        return;
    }
    LostTo(w);
}
