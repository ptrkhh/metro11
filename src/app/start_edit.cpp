#include "start_edit.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "app.h"
#include "apps.h"
#include "apps_view.h"
#include "drop_target.h"
#include "files.h"
#include "launch.h"
#include "layout_edit.h"
#include "live_tiles.h"
#include "look.h"
#include "menu.h"
#include "menu_rows.h"
#include "motion.h"
#include "name_box.h"
#include "notifications.h"
#include "same_text.h"
#include "start.h"
#include "start_grid.h"
#include "start_view.h"
#include "start_zoom.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

bool g_unreadable = false;   // start.json couldn't be read, or set aside when broken: never saved over
bool g_unsavedTold = false;  // the notice that changes aren't saved: once per start of the mode

struct Drag {                                // the lifted tile or group
    int tile = -1;                           // an index in TileViews(); -1: none
    int group = -1;                          // an index in GroupViews(); -1: none. `groups` and `refs` are only a tile's
    D2D1_POINT_2F grab{};                    // the point of it that stays under the pointer
    D2D1_POINT_2F pointer{};                 // Start DIPs
    std::vector<std::vector<TileSize>> groups;   // the tiles as the drag began, by group, in TileViews()'s order: their sizes
    std::vector<std::vector<TileRef>> refs;  // ... and their places in the layout
    Drop from, to;                           // its own place and the one it has now, numbered as `groups`. A group's: only
                                             // before.group, numbered as the layout's groups, as MoveGroup's `before`
    DragPlaces places;                       // where the others are, or are sliding to, as in GroupViews() (Start DIPs) and
                                             // TileViews() (none while a group is dragged). Its own is the gap they leave
    ULONGLONG placedMs = 0;                  // when `to` last changed
    int scrolling = 0;                       // Start scrolls to the left (-1) or right (1) under it
    wuc::SpriteVisual bar{nullptr};          // shows a new group
} g_drag;

// The places with the lifted group before the layout's group `before`: as the layout will be drawn then.
DragPlaces GroupPlacesWith(size_t before) {
    const std::vector<GroupView>& groups = GroupViews();
    DragPlaces places;
    places.groups.resize(groups.size());
    float left = look::kStartLeft;
    const auto place = [&](size_t g) {
        places.groups[g] = ui::Snap(left, StartMon().scale);
        left += groups[g].rect.right - groups[g].rect.left + kGroupGap;
    };
    const size_t lifted = size_t(g_drag.group);
    bool placed = false;
    for (size_t g = 0; g < groups.size(); ++g) {
        if (g == lifted) continue;
        if (!placed && groups[g].group >= before) place(lifted), placed = true;
        place(g);
    }
    if (!placed) place(lifted);
    return places;
}

DragPlaces PlacesWith(const Drop& to) {   // the places with the lifted tile or group at `to`
    if (g_drag.group >= 0) return GroupPlacesWith(to.before.group);
    std::vector<float> lefts;
    for (const GroupView& g : GroupViews()) lefts.push_back(g.rect.left);
    DragPlaces places = ::PlacesWith(g_drag.groups, lefts, g_drag.from.before, to, StartRows(StartMon().h));
    for (float& left : places.groups) left = ui::Snap(left, StartMon().scale);   // drawn on whole pixels, as in BuildView
    return places;
}

void SlideOthers(const DragPlaces& to) {   // from wherever they are; what stays, or is already on its way there, is left alone
    const auto slide = [](const wuc::Visual& v, const wchar_t* channel, float was, float now) {
        if (now != was) ui::Move(v, channel, now, motion::kTileSlideMs);
    };
    const DragPlaces& was = g_drag.places;
    for (size_t g = 0; g < to.groups.size(); ++g)
        if (int(g) != g_drag.group) slide(GroupViews()[g].visual, L"Offset.X", was.groups[g], to.groups[g]);
    for (size_t t = 0; t < to.tiles.size(); ++t) {
        if (int(t) == g_drag.tile) continue;
        slide(TileViews()[t].visual, L"Offset.X", was.tiles[t].first, to.tiles[t].first);
        slide(TileViews()[t].visual, L"Offset.Y", was.tiles[t].second, to.tiles[t].second);
    }
    g_drag.places = to;
}

Drop GroupPlaceNow() {   // the lifted group's, from its centre; its own when nothing changes
    std::vector<GroupSpan> shown;
    for (const GroupView& g : GroupViews()) shown.push_back({g.group, g.rect.left, g.rect.right});
    const size_t lifted = size_t(g_drag.group);
    const float x = FromZoomedOut(g_drag.pointer).x - g_drag.grab.x + (shown[lifted].right - shown[lifted].left) / 2;
    return {false, {FindGroupDrop(shown, lifted, x, Layout().groups.size()), 0}};
}

Drop PlaceNow() {   // the lifted tile's, from the pointer and the tile's centre, both in the tile area; its own when nothing changes
    if (g_drag.group >= 0) return GroupPlaceNow();
    const TileView& tile = TileViews()[size_t(g_drag.tile)];
    // ponytail: while Start scrolls at an edge, this position is a frame or two (30 DIP) behind the one on the screen
    const float x = g_drag.pointer.x + ScrollPosition() - look::kStartLeft;
    const float y = g_drag.pointer.y - GroupViews()[0].rect.top;
    const Drop to = FindDrop(g_drag.groups, g_drag.from.before, StartRows(StartMon().h), x,
                             x - g_drag.grab.x + (tile.rect.right - tile.rect.left) / 2,
                             y - g_drag.grab.y + (tile.rect.bottom - tile.rect.top) / 2);
    return DropInLayout(Layout(), g_drag.refs, g_drag.from.before, to) ? to : g_drag.from;
}

void MoveLiftedGroup(D2D1_POINT_2F p) {
    const D2D1_POINT_2F at = FromZoomedOut(p);
    GroupViews()[size_t(g_drag.group)].visual.Offset({at.x - g_drag.grab.x, at.y - g_drag.grab.y, 0});
}

void MoveLiftedTile(D2D1_POINT_2F p) {   // and scroll at the edges
    TileViews()[size_t(g_drag.tile)].visual.Offset({p.x - g_drag.grab.x, p.y - g_drag.grab.y, 0});
    const int scrolling = p.x < look::kDragEdge ? -1 : p.x > StartMon().w - look::kDragEdge ? 1 : 0;
    if (scrolling != g_drag.scrolling) {
        g_drag.scrolling = scrolling;
        ScrollStep(0);
        if (scrolling) ScrollSteadily(float(scrolling) * motion::kDragScroll);
    }
}

Drag TakeDrag() {   // the drag is over; the lifted tile or group is the caller's
    if (g_drag.bar) TilesVisual().Children().Remove(g_drag.bar);
    if (g_drag.scrolling) ScrollStep(0);
    return std::exchange(g_drag, Drag{});
}

// One channel on the main curve, from `start` to `to`. The compositor works `start` out again in every frame, so it can
// name visuals that are moving themselves: nothing jumps. (Reading an Offset here doesn't tell where a slide has got to.)
wuc::ScalarKeyFrameAnimation SlideFrom(const std::wstring& start, float to, int ms) {
    const auto a = ui::Compositor().CreateScalarKeyFrameAnimation();
    a.InsertExpressionKeyFrame(0, start);
    a.InsertKeyFrame(1, to, ui::MainCurve());
    a.Duration(std::chrono::milliseconds(ms));
    return a;
}

// Off any slide, which would win over DragTo, and growing around the pointer.
void Grow(const wuc::Visual& lifted) {
    for (const wchar_t* channel : {L"Offset.X", L"Offset.Y", L"Scale.X", L"Scale.Y"}) lifted.StopAnimation(channel);
    lifted.CenterPoint({g_drag.grab.x, g_drag.grab.y, 0});
    ui::ScaleTo(lifted, motion::kLiftScale, motion::kPressMs);
}

void Raise(const wuc::ContainerVisual& group) {   // above the others
    TilesVisual().Children().Remove(group);
    TilesVisual().Children().InsertAtTop(group);
}

// The lifted group, let go at `from`, goes to its place `to`, above the others.
void SettleGroup(const wuc::ContainerVisual& group, D2D1_POINT_2F from, D2D1_POINT_2F to) {
    Raise(group);
    ui::Animate(group, L"Offset.X", from.x, to.x, 0, motion::kSettleMs);
    ui::Animate(group, L"Offset.Y", from.y, to.y, 0, motion::kSettleMs);
    ui::ScaleTo(group, 1, motion::kSettleMs);
}

// The lifted tile, let go at `from` on the page, goes to its place `to` in `group`. Until it is there it is above all the
// others: they never overlap at rest, so it can stay the topmost.
void Settle(const wuc::Visual& tile, D2D1_POINT_2F from, const wuc::ContainerVisual& group, D2D1_POINT_2F to) {
    tile.Parent().Children().Remove(tile);
    group.Children().InsertAtTop(tile);
    Raise(group);
    const auto x = SlideFrom(L"x - tiles.Offset.X - group.Offset.X", to.x, motion::kSettleMs);
    x.SetScalarParameter(L"x", from.x);
    x.SetReferenceParameter(L"tiles", TilesVisual());
    x.SetReferenceParameter(L"group", group);
    tile.StartAnimation(L"Offset.X", x);
    ui::Animate(tile, L"Offset.Y", from.y - group.Offset().y, to.y, 0, motion::kSettleMs);
    ui::ScaleTo(tile, 1, motion::kSettleMs);
}

// A group's or tile's number, below `count`, kept in its name or `live` while a copy of the layout changes; -1: it has
// none, so it is new. No typed name starts with this character, nor does `live`, which is JSON.
std::wstring Mark(size_t i) { return L'\1' + std::to_wstring(i); }
int Marked(const std::wstring& s, size_t count) {
    const int i = s.starts_with(L'\1') ? _wtoi(s.c_str() + 1) : -1;
    return i < int(count) ? i : -1;
}

// The items about the app itself, the same in the menu of `tile` and in All Apps' (no tile). Each has its own copy of what it
// needs: the app list can be another one by the time it is chosen.
void AddAppItems(std::vector<MenuItem>& items, const App& app, std::optional<TileRef> tile) {
    const size_t bang = app.id.find(L'!');   // a packaged app's ID is <family name>!<app>
    const std::wstring settings = app.packageFullName.empty() || bang == std::wstring::npos
                                      ? L"ms-settings:appsfeatures" : L"ms-settings:appsfeatures-app?" + app.id.substr(0, bang);
    items.push_back({L"Uninstall", [settings, tile, id = app.id, name = app.name] {
        OpenBehindFlip(id, tile, L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel",
                       [&](HWND splash, WPARAM launch) { ShellOpen(settings, L"Settings, to uninstall " + name, splash, launch); });
    }});
    const std::wstring type = std::filesystem::path(app.exe).extension();
    if (!SameText(type, L".exe") && !SameText(type, L".msc")) return;
    items.push_back({L"Open file location", [app, tile] { ShowAppFolder(app, tile); }});
    items.push_back({L"Run as administrator", [app] { RunAppAsAdmin(app); }});
}

MenuItem NewWindowItem(const App& app, std::optional<TileRef> tile) {   // the first command, below a tile's notifications [U]
    return {.name = L"Open new window", .invoke = [id = app.id, tile] { OpenNewWindow(id, tile); }, .line = true};
}

// A notification of `app` in its tile's menu. It has its own copy: a tap opens just this one, also if it has gone since.
MenuItem NoteItem(const Note& note, const std::wstring& app, TileRef tile, int64_t now) {
    const auto open = [note, app, tile] {
        RemoveNotes({note.id});
        if (note.opens == Note::Opens::App) return OpenTile(tile);
        OpenBehindFlip(app, tile, app.c_str(), [&](HWND splash, WPARAM launch) { OpenNote(note, app, splash, launch); });
    };
    return {.name = note.header, .invoke = open, .text = note.text, .time = TimeAgo(note.arrived, now), .dismiss = [id = note.id] { RemoveNotes({id}); }};
}
}   // namespace

bool LoadStartLayout() {
    const LoadedLayout l = LoadLayout(LayoutPath());
    Layout() = l.layout;
    g_unreadable = l.unreadable;
    g_unsavedTold = false;
    return l.existed && !l.broken;
}

bool SaveStartLayout() {
    if (g_unreadable) Log("start: start.json couldn't be read, so the layout isn't saved over it");
    else if (SaveLayout(LayoutPath(), Layout())) return true;
    else Log("start: can't save start.json");
    return false;
}

void ChangeLayout(const std::function<void(StartLayout&)>& change) {
    StartLayout next = Layout(), marked = Layout();
    change(next);
    const bool same = next == Layout();
    if (same && !Dragging()) return;   // a tile or group dropped among its twins changes nothing to save, but they have moved
    const bool open = StartOpen();
    const std::vector<TileView> tiles = TileViews();
    const std::vector<GroupView> groups = GroupViews();
    if (open) {   // which is which afterwards: an app can have two tiles, so its ID doesn't tell
        for (size_t i = 0; i < groups.size(); ++i) marked.groups[groups[i].group].name = Mark(i);
        for (size_t i = 0; i < tiles.size(); ++i) marked.groups[tiles[i].ref.group].tiles[tiles[i].ref.tile].live = Mark(i);
        change(marked);
    }
    if (!same) {
        Layout() = std::move(next);
        const bool saved = (g_unreadable || BackUpLayout(LayoutPath(), false)) && SaveStartLayout();
        if (!saved && !std::exchange(g_unsavedTold, true))
            NotifyStart(L"metro11 can't save your Start layout, so changes will be lost when it closes.");
    }
    if (!open) return;
    const Drag drag = TakeDrag();   // before the rebuild, which would put its tile back
    const float scrolled = ScrollPosition();
    RedrawStart();
    // The two runs can differ when `change` brings a whole layout. Then nothing tells what was where: it all just appears.
    if (!std::equal(marked.groups.begin(), marked.groups.end(), Layout().groups.begin(), Layout().groups.end(),
                    [](const TileGroup& a, const TileGroup& b) { return a.tiles.size() == b.tiles.size(); }))
        return;
    const float shift = std::min(scrolled, ScrollEnd()) - scrolled;   // ScrollPosition() doesn't have RedrawStart's scroll yet
    const auto slide = [](const wuc::Visual& v, const std::wstring& channel, float to, const wuc::Visual& old, float shift) {
        const auto a = SlideFrom(L"old." + channel + L" + shift", to, motion::kTileSlideMs);
        a.SetReferenceParameter(L"old", old);
        a.SetScalarParameter(L"shift", shift);
        v.StartAnimation(channel, a);
    };
    const auto lifted = [&drag](const wuc::Visual& v) {   // a new visual as large as the dragged one was
        v.CenterPoint({drag.grab.x, drag.grab.y, 0});
        v.Scale({motion::kLiftScale, motion::kLiftScale, 1});
    };
    ui::Then(
        [&] {
            for (const GroupView& g : GroupViews()) {
                const TileGroup& was = marked.groups[g.group];
                if (const int i = Marked(was.name, groups.size()); i >= 0) {
                    const wuc::Visual old = groups[size_t(i)].visual;
                    const auto rest = g.visual.Offset();
                    if (i == drag.group) {   // zoomed out, where the scroll doesn't show: no `shift`
                        lifted(g.visual);
                        SettleGroup(g.visual, {old.Offset().x, old.Offset().y}, {rest.x, rest.y});
                    } else {
                        slide(g.visual, L"Offset.X", rest.x, old, shift);
                    }
                }
                for (const TileView& t : TileViews()) {
                    const int i = t.ref.group == g.group ? Marked(was.tiles[t.ref.tile].live, tiles.size()) : -1;
                    if (i < 0) continue;   // another group's; or new: it just appears
                    const wuc::Visual old = tiles[size_t(i)].visual;
                    const auto rest = t.visual.Offset();
                    if (i == drag.tile) {
                        lifted(t.visual);
                        Settle(t.visual, {old.Offset().x, old.Offset().y}, g.visual, {rest.x, rest.y});
                    } else {   // only a dragged tile ever changes its group
                        slide(t.visual, L"Offset.X", rest.x, old, 0);
                        slide(t.visual, L"Offset.Y", rest.y, old, 0);
                    }
                }
            }
        },
        [groups] {});   // kept until then: a slide stops dead when the group it comes from is gone
}

bool ReplaceLayout(StartLayout layout) {
    if (g_unreadable) {
        Log("start: start.json couldn't be read, so nothing is saved over it");
        return false;
    }
    if (!BackUpLayout(LayoutPath(), true)) return false;
    if (!SaveLayout(LayoutPath(), layout)) {
        Log("start: can't save start.json");
        return false;
    }
    if (StartOpen()) {   // a menu and the name box have their tile's or group's place in the old layout
        CloseMenu(true);
        CloseNameBox();
    }
    Layout() = std::move(layout);
    RedrawStart();
    return true;
}

void OpenTileMenu(int tile, bool keyboard) {
    const TileView& view = TileViews()[size_t(tile)];
    const TileRef ref = view.ref;
    const Tile& t = Layout().groups[ref.group].tiles[ref.tile];
    const auto size = [&](const wchar_t* name, TileSize s) {
        return MenuItem{name, [ref, s] { ChangeLayout([ref, s](StartLayout& l) { ResizeTile(l, ref, s); }); }, t.size == s};
    };
    const auto turn = [&](bool Tile::*what) {   // on, or off again
        return [ref, what, on = !(t.*what)] {
            ChangeLayout([=](StartLayout& l) {
                if (ref.group < l.groups.size() && ref.tile < l.groups[ref.group].tiles.size()) l.groups[ref.group].tiles[ref.tile].*what = on;
            });
        };
    };
    const bool desktop = t.app == kDesktopTile;
    std::vector<MenuItem> items;
    std::vector<uint32_t> ids;
    for (const Note& n : TileNotes(tile)) {
        items.push_back(NoteItem(n, t.app, ref, std::time(nullptr)));
        ids.push_back(n.id);
    }
    const auto apps = Apps();
    const App* app = FindApp(*apps, t.app);   // null: the Desktop tile, or an app uninstalled just now
    if (app && !t.newWindow) items.push_back(NewWindowItem(*app, ref));
    if (!ids.empty()) items.push_back({.name = L"Clear notifications", .invoke = [ids] { RemoveNotes(ids); }, .line = items.back().dismiss != nullptr, .ofNotes = true});
    if (!desktop) items.push_back({t.liveOff ? L"Turn live tile on" : L"Turn live tile off", turn(&Tile::liveOff)});
    items.push_back(size(L"Small", TileSize::Small));
    items.back().line = !desktop;
    items.push_back(size(L"Medium", TileSize::Medium));
    items.push_back(size(L"Wide", TileSize::Wide));
    items.push_back(size(L"Large", TileSize::Large));
    if (!desktop) items.push_back({L"Always open a new window", turn(&Tile::newWindow), t.newWindow, true});
    if (app) AddAppItems(items, *app, ref);
    items.push_back({L"Unpin from Start", [ref] { ChangeLayout([ref](StartLayout& l) { UnpinTile(l, ref); }); }, false, true});
    const float scrolled = ScrollPosition();
    OpenMenu(StartMonitor(), ui::StartScale(),
             {view.rect.left - scrolled, view.rect.top, view.rect.right - scrolled, view.rect.bottom}, true, std::move(items),
             StartLayer()->Hwnd(), StartLostForeground, keyboard);
}

void OpenGroupMenu(int group) {
    const size_t at = GroupViews()[size_t(group)].group;
    const D2D1_RECT_F tiles = GroupOnScreen(group);
    const float top = tiles.top - look::kGroupNameAbove;
    const D2D1_RECT_F line{tiles.left, top, tiles.right, top + look::kGroupNameHeight};
    OpenMenu(StartMonitor(), ui::StartScale(), {line.left, line.top, line.right, ZoomedOut() ? tiles.bottom : line.bottom}, true,
             {{L"Name group", [at, line] {
                 const std::wstring was = Layout().groups[at].name;
                 AskName(StartMonitor(), ui::StartScale(), line, was, StartLayer()->Hwnd(), [at, was](const std::wstring& name) {
                     if (name != was) ChangeLayout([&](StartLayout& l) { RenameGroup(l, at, name); });   // an imported one can be too long for RenameGroup
                 });
             }}},
             StartLayer()->Hwnd(), StartLostForeground);
}

void OpenAppMenu(int row, bool keyboard) {
    const AppRow& view = AppRowViews()[size_t(row)];
    const auto apps = Apps();
    const App* app = FindApp(*apps, view.app);
    if (!app) return;   // just uninstalled: the new list takes its row away
    std::vector<MenuItem> items{NewWindowItem(*app, {})};
    if (IsPinned(Layout(), app->id))
        items.push_back({L"Unpin from Start", [id = app->id] { ChangeLayout([&id](StartLayout& l) { UnpinApp(l, id); }); }});
    else
        items.push_back({L"Pin to Start", [id = app->id] {
            if (!FindApp(*Apps(), id)) return;   // uninstalled meanwhile: its tile wouldn't show
            ChangeLayout([&id](StartLayout& l) { PinApp(l, id); });
            if (!IsPinned(Layout(), id)) NotifyStart(L"Start is full. Unpin an app to make room for this one.");
        }});
    AddAppItems(items, *app, {});
    const float scrolled = AppsScroller().Position();
    OpenMenu(StartMonitor(), ui::StartScale(),
             {view.rect.left - scrolled, view.rect.top, view.rect.right - scrolled, view.rect.bottom}, true, std::move(items),
             StartLayer()->Hwnd(), StartLostForeground, keyboard);
}

void BeginDrag(int tile, D2D1_POINT_2F grabbed, D2D1_POINT_2F pointer) {
    const std::vector<TileView>& tiles = TileViews();
    const TileView& lifted = tiles[size_t(tile)];
    g_drag = {};
    g_drag.tile = tile;
    g_drag.grab = {grabbed.x + ScrollPosition() - lifted.rect.left, grabbed.y - lifted.rect.top};
    for (const GroupView& g : GroupViews()) {
        std::vector<TileSize> sizes;
        std::vector<TileRef> refs;
        for (size_t i = 0; i < tiles.size(); ++i) {
            if (tiles[i].ref.group != g.group) continue;
            if (int(i) == tile) g_drag.from.before = {g_drag.groups.size(), refs.size()};
            sizes.push_back(Layout().groups[g.group].tiles[tiles[i].ref.tile].size);
            refs.push_back(tiles[i].ref);
        }
        g_drag.groups.push_back(std::move(sizes));
        g_drag.refs.push_back(std::move(refs));
    }
    g_drag.to = g_drag.from;
    g_drag.places = PlacesWith(g_drag.from);
    const D2D1_RECT_F& area = GroupViews()[0].rect;
    g_drag.bar = ui::Fill(look::kDropBar, area.bottom - area.top, CurrentSettings().startAccent);
    g_drag.bar.IsVisible(false);
    TilesVisual().Children().InsertAtTop(g_drag.bar);
    ScrollStep(0);   // the mouse can lift a tile while the wheel's scroll still coasts

    // On the page, above the groups and the header, and not scrolled: only the pointer moves it.
    const wuc::Visual v = lifted.visual;
    v.Parent().Children().Remove(v);
    PageVisual().Children().InsertAtTop(v);
    Grow(v);
    DragTo(pointer);
}

void BeginGroupDrag(int group, D2D1_POINT_2F grabbed, D2D1_POINT_2F pointer) {
    const GroupView& lifted = GroupViews()[size_t(group)];
    const D2D1_POINT_2F at = FromZoomedOut(grabbed);
    g_drag = {};
    g_drag.group = group;
    g_drag.grab = {at.x - lifted.rect.left, at.y - lifted.rect.top};
    g_drag.from = g_drag.to = {false, {lifted.group, 0}};
    g_drag.places = PlacesWith(g_drag.from);
    Raise(lifted.visual);   // it stays in the picture, so its names go along
    Grow(lifted.visual);
    DragTo(pointer);
}

bool Dragging() { return g_drag.tile >= 0 || g_drag.group >= 0; }

void DragTo(D2D1_POINT_2F p) {
    g_drag.pointer = p;
    g_drag.group >= 0 ? MoveLiftedGroup(p) : MoveLiftedTile(p);
    if (GetTickCount64() - g_drag.placedMs < motion::kPlaceMs) return;
    const Drop to = PlaceNow();
    if (to == g_drag.to) return;
    g_drag.to = to;
    g_drag.placedMs = GetTickCount64();
    SlideOthers(PlacesWith(to));
    if (g_drag.group >= 0) return;
    g_drag.bar.IsVisible(to.newGroup);
    if (!to.newGroup) return;
    const std::vector<GroupView>& groups = GroupViews();   // the middle of the gap the pointer is in
    const float x = to.before.group < groups.size() ? groups[to.before.group].rect.left - kGroupGap / 2 : groups.back().rect.right + kGroupGap / 2;
    g_drag.bar.Offset({ui::Snap(x - look::kDropBar / 2, StartMon().scale), groups[0].rect.top, 0});
}

void DragTick() { DragTo(g_drag.pointer); }

void DropDragged(D2D1_POINT_2F p) {
    DragTo(p);
    // Whatever showed last: the place is the one for where the pointer lifted.
    if (g_drag.group >= 0) {
        const size_t from = g_drag.from.before.group, before = PlaceNow().before.group;
        if (before == from) EndDrag();
        else ChangeLayout([=](StartLayout& l) { MoveGroup(l, from, before); });
        return;
    }
    const std::optional<Drop> to = DropInLayout(Layout(), g_drag.refs, g_drag.from.before, PlaceNow());
    if (!to) {
        EndDrag();
        return;
    }
    const TileRef from = TileViews()[size_t(g_drag.tile)].ref;
    ChangeLayout([&](StartLayout& l) {
        if (to->newGroup) MoveTileToNewGroup(l, from, to->before.group);
        else MoveTile(l, from, to->before);
    });
}

void EndDrag() {
    if (!Dragging()) return;
    SlideOthers(PlacesWith(g_drag.from));
    const Drag drag = TakeDrag();
    if (drag.group >= 0) {
        const GroupView& g = GroupViews()[size_t(drag.group)];
        SettleGroup(g.visual, {g.visual.Offset().x, g.visual.Offset().y}, {drag.places.groups[size_t(drag.group)], g.rect.top});
        return;
    }
    const wuc::Visual tile = TileViews()[size_t(drag.tile)].visual;
    const auto [x, y] = drag.places.tiles[size_t(drag.tile)];
    Settle(tile, {tile.Offset().x, tile.Offset().y}, GroupViews()[drag.from.before.group].visual, {x, y});
}
