#include "start_edit.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include "app.h"
#include "drop_target.h"
#include "files.h"
#include "layout_edit.h"
#include "look.h"
#include "menu.h"
#include "motion.h"
#include "start.h"
#include "start_grid.h"
#include "start_view.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

bool g_unreadable = false;   // start.json couldn't be read, or set aside when broken: never saved over

// start.json as the user had it before the first change, kept once. False: it couldn't be, so saving could lose it.
bool KeepBackup() {
    const std::filesystem::path file = LayoutPath();
    std::filesystem::path backup = file;
    backup += L".bak";
    if (CopyFileW(file.c_str(), backup.c_str(), TRUE)) {
        Log("start: start.json kept as start.json.bak");
        return true;
    }
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_EXISTS || error == ERROR_FILE_NOT_FOUND) return true;   // kept before, or nothing to keep
    Log("start: can't copy start.json to start.json.bak (error %lu), so the change isn't saved", error);
    return false;
}

struct Places {                              // where the shown tiles are, or are sliding to
    std::vector<D2D1_POINT_2F> tiles;        // each one's place in its group, as in TileViews()
    std::vector<float> groups;               // each one's left edge, Start DIPs, as in GroupViews()
};

struct Drag {                                // the lifted tile
    int tile = -1;                           // an index in TileViews(); -1: none
    D2D1_POINT_2F grab{};                    // the point of it that stays under the pointer
    D2D1_POINT_2F pointer{};                 // Start DIPs
    std::vector<std::vector<int>> groups;    // the tiles as the drag began, by group: indexes in TileViews()
    std::vector<TileSize> sizes;             // each one's, as in TileViews()
    Drop from, to;                           // its own place and the one it has now, numbered as `groups`
    Places places;                           // the others'; its own is the gap they leave
    ULONGLONG placedMs = 0;                  // when `to` last changed
    int scrolling = 0;                       // Start scrolls to the left (-1) or right (1) under it
    wuc::SpriteVisual bar{nullptr};          // shows a new group
} g_drag;

std::vector<std::vector<TileSize>> SizesOf(const std::vector<std::vector<int>>& groups) {
    std::vector<std::vector<TileSize>> sizes;
    for (const auto& g : groups) {
        sizes.emplace_back();
        for (const int i : g) sizes.back().push_back(g_drag.sizes[size_t(i)]);
    }
    return sizes;
}

// The places with the lifted tile at `to`. Each group is placed by itself, as FindDrop measures, from the left edge it
// had as the drag began: what the pointer is over stays there. Only a group that grew pushes the later ones right.
Places PlacesWith(const Drop& to) {
    std::vector<std::vector<int>> groups = g_drag.groups;
    const TileRef from = g_drag.from.before;
    groups[from.group].erase(groups[from.group].begin() + ptrdiff_t(from.tile));
    if (!to.newGroup) {
        const bool past = to.before.group == from.group && to.before.tile > from.tile;   // numbered with the tile still there
        std::vector<int>& g = groups[to.before.group];
        g.insert(g.begin() + ptrdiff_t(to.before.tile - past), g_drag.tile);
    }
    const std::vector<std::vector<TileSize>> sizes = SizesOf(groups);
    Places places;
    places.tiles.resize(g_drag.sizes.size());
    float free = 0;   // from here on there is room for the next group
    for (size_t g = 0; g < groups.size(); ++g) {
        const GroupRects r = PlaceTiles({sizes[g]}, StartRows(StartMon().h))[0];
        const float left = std::max(GroupViews()[g].rect.left, free);
        places.groups.push_back(ui::Snap(left, StartMon().scale));
        for (size_t t = 0; t < groups[g].size(); ++t) places.tiles[size_t(groups[g][t])] = {r.tiles[t].x, r.tiles[t].y};
        if (r.width > 0) free = left + r.width + kGroupGap;
    }
    return places;
}

void SlideOthers(const Places& to) {   // from wherever they are; what stays, or is already on its way there, is left alone
    const auto slide = [](const wuc::Visual& v, const wchar_t* channel, float was, float now) {
        if (now != was) ui::Move(v, channel, now, motion::kTileSlideMs);
    };
    const Places& was = g_drag.places;
    for (size_t g = 0; g < to.groups.size(); ++g) slide(GroupViews()[g].visual, L"Offset.X", was.groups[g], to.groups[g]);
    for (size_t t = 0; t < to.tiles.size(); ++t) {
        if (int(t) == g_drag.tile) continue;
        slide(TileViews()[t].visual, L"Offset.X", was.tiles[t].x, to.tiles[t].x);
        slide(TileViews()[t].visual, L"Offset.Y", was.tiles[t].y, to.tiles[t].y);
    }
    g_drag.places = to;
}

Drop PlaceNow() {   // the lifted tile's, from the pointer and the tile's centre, both in the tile area
    const TileView& tile = TileViews()[size_t(g_drag.tile)];
    const float x = g_drag.pointer.x + ScrollPosition() - look::kStartLeft;
    const float y = g_drag.pointer.y - GroupViews()[0].rect.top;
    const Drop to = FindDrop(SizesOf(g_drag.groups), g_drag.from.before, StartRows(StartMon().h), x,
                             x - g_drag.grab.x + (tile.rect.right - tile.rect.left) / 2,
                             y - g_drag.grab.y + (tile.rect.bottom - tile.rect.top) / 2);
    // Alone in its group and beside it: that is where it was.
    const size_t own = g_drag.from.before.group;
    if (to.newGroup && g_drag.groups[own].size() == 1 && (to.before.group == own || to.before.group == own + 1)) return g_drag.from;
    return to;
}

Drag TakeDrag() {   // the drag is over; the lifted tile is the caller's
    if (g_drag.bar) TilesVisual().Children().Remove(g_drag.bar);
    if (g_drag.scrolling) ScrollStep(0);
    return std::exchange(g_drag, Drag{});
}

wuc::CompositionEasingFunction MainCurve() {
    return ui::Compositor().CreateCubicBezierEasingFunction({motion::kEaseX1, motion::kEaseY1}, {motion::kEaseX2, motion::kEaseY2});
}

void ScaleTo(const wuc::Visual& v, float scale, int ms) {   // from what it is now, as ui::Press does
    const auto a = ui::Compositor().CreateVector3KeyFrameAnimation();
    a.InsertKeyFrame(1, {scale, scale, 1}, MainCurve());
    a.Duration(std::chrono::milliseconds(ms));
    v.StartAnimation(L"Scale", a);
}

// One channel on the main curve, from `start` to `to`. The compositor works `start` out again in every frame, so it can
// name visuals that are moving themselves: nothing jumps. (Reading an Offset here doesn't tell where a slide has got to.)
wuc::ScalarKeyFrameAnimation SlideFrom(const std::wstring& start, float to, int ms) {
    const auto a = ui::Compositor().CreateScalarKeyFrameAnimation();
    a.InsertExpressionKeyFrame(0, start);
    a.InsertKeyFrame(1, to, MainCurve());
    a.Duration(std::chrono::milliseconds(ms));
    return a;
}

// The lifted tile, let go at `from` on the page, goes to its place `to` in `group`. Until it is there it is above all the
// others: they never overlap at rest, so it can stay the topmost.
void Settle(const wuc::Visual& tile, D2D1_POINT_2F from, const wuc::ContainerVisual& group, D2D1_POINT_2F to) {
    tile.Parent().Children().Remove(tile);
    group.Children().InsertAtTop(tile);
    TilesVisual().Children().Remove(group);
    TilesVisual().Children().InsertAtTop(group);
    const auto x = SlideFrom(L"x - tiles.Offset.X - group.Offset.X", to.x, motion::kSettleMs);
    x.SetScalarParameter(L"x", from.x);
    x.SetReferenceParameter(L"tiles", TilesVisual());
    x.SetReferenceParameter(L"group", group);
    tile.StartAnimation(L"Offset.X", x);
    ui::Animate(tile, L"Offset.Y", from.y - group.Offset().y, to.y, 0, motion::kSettleMs);
    ScaleTo(tile, 1, motion::kSettleMs);
}

// A group's or tile's number, below `count`, kept in its name or `live` while a copy of the layout changes; -1: it has
// none, so it is new. No typed name starts with this character, nor does `live`, which is JSON.
std::wstring Mark(size_t i) { return L'\1' + std::to_wstring(i); }
int Marked(const std::wstring& s, size_t count) {
    const int i = s.starts_with(L'\1') ? _wtoi(s.c_str() + 1) : -1;
    return i < int(count) ? i : -1;
}
}   // namespace

bool LoadStartLayout() {
    const LoadedLayout l = LoadLayout(LayoutPath());
    Layout() = l.layout;
    g_unreadable = l.unreadable;
    return l.existed && !l.broken;
}

void SaveStartLayout() {
    if (g_unreadable) Log("start: start.json couldn't be read, so the layout isn't saved over it");
    else if (!SaveLayout(LayoutPath(), Layout())) Log("start: can't save start.json");
}

void ChangeLayout(const std::function<void(StartLayout&)>& change) {
    StartLayout next = Layout(), marked = Layout();
    change(next);
    const bool same = next == Layout();
    if (same && !Dragging()) return;   // a tile dropped among its twins changes nothing to save, but they have moved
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
        if (g_unreadable || KeepBackup()) SaveStartLayout();
    }
    if (!open) return;
    const Drag drag = TakeDrag();   // before the rebuild, which would put its tile back
    const float scrolled = ScrollPosition();
    RedrawStart();
    const float shift = std::min(scrolled, ScrollEnd()) - scrolled;   // ScrollPosition() doesn't have RedrawStart's scroll yet
    const auto slide = [](const wuc::Visual& v, const std::wstring& channel, float to, const wuc::Visual& old, float shift) {
        const auto a = SlideFrom(L"old." + channel + L" + shift", to, motion::kTileSlideMs);
        a.SetReferenceParameter(L"old", old);
        a.SetScalarParameter(L"shift", shift);
        v.StartAnimation(channel, a);
    };
    ui::Then(
        [&] {
            for (const GroupView& g : GroupViews()) {
                const TileGroup& was = marked.groups[g.group];
                if (const int i = Marked(was.name, groups.size()); i >= 0)
                    slide(g.visual, L"Offset.X", g.visual.Offset().x, groups[size_t(i)].visual, shift);
                for (const TileView& t : TileViews()) {
                    const int i = t.ref.group == g.group ? Marked(was.tiles[t.ref.tile].live, tiles.size()) : -1;
                    if (i < 0) continue;   // another group's; or new: it just appears
                    const wuc::Visual old = tiles[size_t(i)].visual;
                    const auto rest = t.visual.Offset();
                    if (i == drag.tile) {
                        t.visual.CenterPoint({drag.grab.x, drag.grab.y, 0});
                        t.visual.Scale({motion::kLiftScale, motion::kLiftScale, 1});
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

void OpenTileMenu(int tile, bool keyboard) {
    const TileView& view = TileViews()[size_t(tile)];
    const TileRef ref = view.ref;
    const Tile& t = Layout().groups[ref.group].tiles[ref.tile];
    const auto size = [&](const wchar_t* name, TileSize s) {
        return MenuItem{name, [ref, s] { ChangeLayout([ref, s](StartLayout& l) { ResizeTile(l, ref, s); }); }, t.size == s};
    };
    std::vector<MenuItem> items{size(L"Small", TileSize::Small), size(L"Medium", TileSize::Medium),
                                size(L"Wide", TileSize::Wide), size(L"Large", TileSize::Large)};
    if (t.app != kDesktopTile)
        items.push_back({L"Always open a new window", [ref, on = !t.newWindow] {
            ChangeLayout([ref, on](StartLayout& l) {
                if (ref.group < l.groups.size() && ref.tile < l.groups[ref.group].tiles.size())
                    l.groups[ref.group].tiles[ref.tile].newWindow = on;
            });
        }, t.newWindow, true});
    items.push_back({L"Unpin from Start", [ref] { ChangeLayout([ref](StartLayout& l) { UnpinTile(l, ref); }); }, false, true});
    const float scrolled = ScrollPosition();
    OpenMenu(StartMonitor(), ui::StartScale(),
             {view.rect.left - scrolled, view.rect.top, view.rect.right - scrolled, view.rect.bottom}, true, std::move(items),
             StartLayer()->Hwnd(), [] { CloseStart(true); }, keyboard);
}

void BeginDrag(int tile, D2D1_POINT_2F grabbed, D2D1_POINT_2F pointer) {
    const std::vector<TileView>& tiles = TileViews();
    const TileView& lifted = tiles[size_t(tile)];
    g_drag = {};
    g_drag.tile = tile;
    g_drag.grab = {grabbed.x - lifted.rect.left, grabbed.y - lifted.rect.top};
    for (const GroupView& g : GroupViews()) {
        std::vector<int> in;
        for (size_t i = 0; i < tiles.size(); ++i) {
            if (tiles[i].ref.group != g.group) continue;
            if (int(i) == tile) g_drag.from.before = {g_drag.groups.size(), in.size()};
            in.push_back(int(i));
        }
        g_drag.groups.push_back(std::move(in));
    }
    for (const TileView& t : tiles) g_drag.sizes.push_back(Layout().groups[t.ref.group].tiles[t.ref.tile].size);
    g_drag.to = g_drag.from;
    g_drag.places = PlacesWith(g_drag.from);
    const D2D1_RECT_F& area = GroupViews()[0].rect;
    g_drag.bar = ui::Fill(look::kDropBar, area.bottom - area.top, CurrentSettings().startAccent);
    g_drag.bar.IsVisible(false);
    TilesVisual().Children().InsertAtTop(g_drag.bar);
    ScrollStep(0);   // the mouse can lift a tile while the wheel's scroll still coasts

    // On the page, above the groups and the header, and not scrolled: only the pointer moves it.
    const wuc::Visual v = lifted.visual;
    for (const wchar_t* channel : {L"Offset.X", L"Offset.Y"}) v.StopAnimation(channel);   // a slide would win over DragTo
    v.Parent().Children().Remove(v);
    PageVisual().Children().InsertAtTop(v);
    v.CenterPoint({g_drag.grab.x, g_drag.grab.y, 0});   // it grows around the pointer
    ScaleTo(v, motion::kLiftScale, motion::kPressMs);
    DragTo(pointer);
}

bool Dragging() { return g_drag.tile >= 0; }

void DragTo(D2D1_POINT_2F p) {
    g_drag.pointer = p;
    TileViews()[size_t(g_drag.tile)].visual.Offset({p.x - g_drag.grab.x, p.y - g_drag.grab.y, 0});
    const int scrolling = p.x < look::kDragEdge ? -1 : p.x > StartMon().w - look::kDragEdge ? 1 : 0;
    if (scrolling != g_drag.scrolling) {
        g_drag.scrolling = scrolling;
        ScrollStep(0);
        if (scrolling) ScrollSteadily(float(scrolling) * motion::kDragScroll);
    }
    if (GetTickCount64() - g_drag.placedMs < motion::kPlaceMs) return;
    const Drop to = PlaceNow();
    if (to == g_drag.to) return;
    g_drag.to = to;
    g_drag.placedMs = GetTickCount64();
    SlideOthers(PlacesWith(to));
    g_drag.bar.IsVisible(to.newGroup);
    if (!to.newGroup) return;
    const std::vector<GroupView>& groups = GroupViews();   // the middle of the gap the pointer is in
    const float x = to.before.group < groups.size() ? groups[to.before.group].rect.left - kGroupGap / 2 : groups.back().rect.right + kGroupGap / 2;
    g_drag.bar.Offset({ui::Snap(x - look::kDropBar / 2, StartMon().scale), groups[0].rect.top, 0});
}

void DragTick() { DragTo(g_drag.pointer); }

void DropTile(D2D1_POINT_2F p) {
    DragTo(p);
    const Drop to = PlaceNow();   // whatever showed last: the place is the one for where the pointer lifted
    if (to == g_drag.from) {
        EndDrag();
        return;
    }
    // FindDrop counts what is shown. In the layout: just before the tile or group it names, or at the end.
    const TileRef from = TileViews()[size_t(g_drag.tile)].ref;
    const size_t g = to.before.group;
    TileRef before{g < GroupViews().size() ? GroupViews()[g].group : Layout().groups.size(), 0};
    if (!to.newGroup)
        before.tile = to.before.tile < g_drag.groups[g].size() ? TileViews()[size_t(g_drag.groups[g][to.before.tile])].ref.tile
                                                               : Layout().groups[before.group].tiles.size();
    ChangeLayout([&](StartLayout& l) {
        if (to.newGroup) MoveTileToNewGroup(l, from, before.group);
        else MoveTile(l, from, before);
    });
}

void EndDrag() {
    if (!Dragging()) return;
    SlideOthers(PlacesWith(g_drag.from));
    const Drag drag = TakeDrag();
    const wuc::Visual tile = TileViews()[size_t(drag.tile)].visual;
    Settle(tile, {tile.Offset().x, tile.Offset().y}, GroupViews()[drag.from.before.group].visual, drag.places.tiles[size_t(drag.tile)]);
}
