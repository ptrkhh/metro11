#include "start.h"
#include <winrt/Windows.UI.Composition.Interactions.h>
#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include <vector>
#include "app.h"
#include "apps.h"
#include "charms.h"
#include "edges.h"
#include "files.h"
#include "look.h"
#include "motion.h"
#include "pane.h"
#include "start_grid.h"
#include "start_layout.h"
#include "tile_color.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;
namespace wuci = winrt::Windows::UI::Composition::Interactions;

struct TileView {
    std::wstring app;               // the Apps folder ID, or kDesktopTile
    D2D1_RECT_F rect;               // what it covers with the tracker at 0, in Start DIPs from the monitor's top-left
    wuc::SpriteVisual visual{nullptr};
};

std::unique_ptr<ui::Layer> g_layer;
wuc::ContainerVisual g_page{nullptr};                 // everything Start shows
wuc::SpriteVisual g_background{nullptr};
wuc::ContainerVisual g_header{nullptr};               // "Start", and the top right (Task 10)
wuc::ContainerVisual g_stage{nullptr};                // the tiles' static stage: it shrinks as Start closes
wuc::ContainerVisual g_scroll{nullptr};               // the tiles; its Offset.X follows the tracker
std::vector<wuc::ContainerVisual> g_groups;           // inside g_scroll; the opening slides each in
std::vector<TileView> g_tiles;
wuci::InteractionTracker g_tracker{nullptr};
float g_position = 0;                                 // the tracker's latest position, kept within its ends
ULONGLONG g_movedMs = 0;                              // when the tiles last moved
std::shared_ptr<const std::vector<App>> g_drawn;      // the app list the tiles were drawn from
HWND g_app = nullptr;
HMONITOR g_monitor = nullptr;
ui::Monitor g_mon{};
StartLayout g_layout;
bool g_firstRun = false, g_layoutUnreadable = false;
bool g_open = false, g_active = false;
unsigned g_generation = 0;   // so an old close animation can't hide a newer opening

struct TrackerOwner : winrt::implements<TrackerOwner, wuci::IInteractionTrackerOwner> {
    void CustomAnimationStateEntered(const wuci::InteractionTracker&, const wuci::InteractionTrackerCustomAnimationStateEnteredArgs&) {}
    void IdleStateEntered(const wuci::InteractionTracker&, const wuci::InteractionTrackerIdleStateEnteredArgs&) {}
    void InertiaStateEntered(const wuci::InteractionTracker&, const wuci::InteractionTrackerInertiaStateEnteredArgs&) {}
    void InteractingStateEntered(const wuci::InteractionTracker&, const wuci::InteractionTrackerInteractingStateEnteredArgs&) {}
    void RequestIgnored(const wuci::InteractionTracker&, const wuci::InteractionTrackerRequestIgnoredArgs&) {}
    void ValuesChanged(const wuci::InteractionTracker& tracker, const wuci::InteractionTrackerValuesChangedArgs& args) {
        // A flick carries the tracker past an end (74 DIP at 2000 DIP/s) and back; the tiles stop at the end instead.
        const float x = std::clamp(args.Position().x, 0.0f, tracker.MaxPosition().x);
        if (std::abs(x - g_position) > 0.2f) g_movedMs = GetTickCount64();   // it settles back at an end by 0.1 DIP
        g_position = x;
    }
};

bool StartMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);

std::vector<std::wstring> PinnedIds() {
    std::vector<std::wstring> ids;
    for (const TileGroup& g : g_layout.groups)
        for (const Tile& t : g.tiles)
            if (t.app != kDesktopTile) ids.push_back(t.app);
    return ids;
}

void Create() {
    g_layer = std::make_unique<ui::Layer>(0, StartMessage);
    const wuc::Compositor c = ui::Compositor();
    g_page = c.CreateContainerVisual();
    g_layer->Root().Children().InsertAtTop(g_page);
    g_stage = c.CreateContainerVisual();
    g_scroll = c.CreateContainerVisual();
    g_stage.Children().InsertAtTop(g_scroll);
    g_tracker = wuci::InteractionTracker::CreateWithOwner(c, winrt::make<TrackerOwner>());
    g_tracker.MinPosition({0, 0, 0});
    g_tracker.MaxPosition({0, 0, 0});
}

wuc::SpriteVisual TileSprite(const Tile& tile, const App* app, float w, float h, uint32_t accent) {
    const uint32_t color = app && app->tileColor ? app->tileColor : accent;
    const std::wstring name = app ? app->name : L"Desktop";
    const bool named = tile.size != TileSize::Small;   // small tiles show no name (Windows 8.1)
    const float icon = tile.size == TileSize::Small ? look::kIconSmall : tile.size == TileSize::Large ? look::kIconLarge : look::kIconMedium;
    return ui::Sprite(w, h, g_mon.scale, [=](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w, h}, color);
        const float y = (h - icon) / 2 - (named ? 8 : 0);
        const D2D1_RECT_F box{(w - icon) / 2, y, (w + icon) / 2, y + icon};
        if (app) ui::Bitmap(dc, app->icon, box);
        else ui::Glyph(dc, glyph::kDesktop, icon * 0.75f, box, look::kText);
        if (named)
            ui::Text(dc, name, look::kTileName, DWRITE_FONT_WEIGHT_SEMI_LIGHT,
                     {look::kTilePad, h - look::kTileNameHeight, w - look::kTilePad, h - 4}, TileTextColor(color),
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
}

// Everything Start shows, for monitor m at the current settings. Visuals are made fresh each time.
void Build(HMONITOR m) {
    if (!g_layer) Create();
    const wuc::Compositor c = ui::Compositor();
    const Settings& s = CurrentSettings();
    const auto apps = g_drawn = Apps();
    g_monitor = m;
    g_mon = ui::MonitorOf(m, ui::StartScale());
    const float scale = g_mon.scale;
    g_page.Children().RemoveAll();
    g_scroll.Children().RemoveAll();
    g_groups.clear();
    g_tiles.clear();

    g_background = ui::Fill(g_mon.w, g_mon.h, s.startBackground);
    g_page.Children().InsertAtTop(g_background);
    g_header = c.CreateContainerVisual();
    const wuc::SpriteVisual title = ui::Sprite(400, look::kStartTitleHeight, scale, [](ID2D1DeviceContext* dc) {
        ui::Text(dc, L"Start", look::kStartTitle, DWRITE_FONT_WEIGHT_LIGHT, {0, 0, 400, look::kStartTitleHeight}, look::kText);
    });
    title.Offset({ui::Snap(look::kStartLeft, scale), ui::Snap(look::kStartTitleTop, scale), 0});
    g_header.Children().InsertAtTop(title);
    g_page.Children().InsertAtTop(g_header);
    // The stage outlives a build: a close animation still running on it would win over these (as in ui::JumpX).
    for (const wchar_t* channel : {L"Opacity", L"Scale.X", L"Scale.Y"}) g_stage.StopAnimation(channel);
    g_stage.Scale({1, 1, 1});
    g_stage.Opacity(1);
    g_page.Children().InsertAtTop(g_stage);

    // The tiles whose apps are installed (an uninstalled app's tile stays in the file, hidden).
    std::vector<std::vector<TileSize>> sizes;
    std::vector<std::vector<const Tile*>> shown;
    for (const TileGroup& g : g_layout.groups) {
        sizes.emplace_back();
        shown.emplace_back();
        for (const Tile& t : g.tiles)
            if (t.app == kDesktopTile || FindApp(*apps, t.app)) {
                sizes.back().push_back(t.size);
                shown.back().push_back(&t);
            }
    }
    const int rows = StartRows(g_mon.h);
    const float top = ui::Snap(look::kStartTop + std::max(0.0f, g_mon.h - 215 - float(rows) * 160) / 2, scale);
    const std::vector<GroupRects> placed = PlaceTiles(sizes, rows);
    for (size_t gi = 0; gi < placed.size(); ++gi) {
        const GroupRects& g = placed[gi];
        if (g.tiles.empty()) continue;
        const wuc::ContainerVisual group = c.CreateContainerVisual();
        group.Size({g.width, float(rows) * 160 - kTileGap});
        group.Offset({ui::Snap(look::kStartLeft + g.x, scale), top, 0});   // whole pixels, so its text stays sharp
        if (const std::wstring& name = g_layout.groups[gi].name; !name.empty()) {
            const wuc::SpriteVisual label = ui::Sprite(g.width, 28, scale, [name, w = g.width](ID2D1DeviceContext* dc) {
                ui::Text(dc, name, look::kGroupName, DWRITE_FONT_WEIGHT_SEMI_LIGHT, {0, 0, w, 28}, look::kText);
            });
            label.Offset({0, ui::Snap(-look::kGroupNameAbove, scale), 0});
            group.Children().InsertAtTop(label);
        }
        for (size_t ti = 0; ti < g.tiles.size(); ++ti) {
            const TileRect& r = g.tiles[ti];
            const Tile& tile = *shown[gi][ti];
            const App* app = tile.app == kDesktopTile ? nullptr : FindApp(*apps, tile.app);
            const wuc::SpriteVisual sprite = TileSprite(tile, app, r.w, r.h, s.startAccent);
            sprite.Offset({r.x - g.x, r.y, 0});   // whole DIPs: the grid is in 80 DIP units
            group.Children().InsertAtTop(sprite);
            const float x = look::kStartLeft + r.x, y = top + r.y;
            g_tiles.push_back({tile.app, {x, y, x + r.w, y + r.h}, sprite});
        }
        g_scroll.Children().InsertAtTop(group);
        g_groups.push_back(group);
    }
    const float content = look::kStartLeft + GridWidth(placed) + look::kStartLeft;
    g_tracker.MaxPosition({std::max(0.0f, content - g_mon.w), 0, 0});
    // The tiles follow the tracker, but not past its ends, and in whole pixels, so text is sharp wherever a scroll rests.
    const auto follow = c.CreateExpressionAnimation(
        L"-Round(Clamp(tracker.Position.X, tracker.MinPosition.X, tracker.MaxPosition.X) * scale) / scale");
    follow.SetReferenceParameter(L"tracker", g_tracker);
    follow.SetScalarParameter(L"scale", scale);
    g_scroll.StartAnimation(L"Offset.X", follow);
}

void Enter() {   // the opening's motion
    ui::Animate(g_background, L"Opacity", 0, 1, 0, motion::kStartBackgroundMs, true);
    ui::Animate(g_header, L"Opacity", 0, 1, motion::kStartTitleDelayMs, motion::kStartTitleFadeMs, true);
    for (size_t i = 0; i < g_groups.size(); ++i) {
        const wuc::ContainerVisual& g = g_groups[i];
        const int delay = motion::kStartEnterDelayMs + int(i) * motion::kStartEnterStaggerMs;
        g.CenterPoint({g.Size().x / 2, g.Size().y / 2, 0});
        const float x = g.Offset().x;
        ui::Animate(g, L"Offset.X", x + motion::kStartEnterDip, x, delay, motion::kStartEnterSlideMs);
        ui::Animate(g, L"Scale.X", motion::kStartEnterScale, 1, delay, motion::kStartEnterScaleMs);
        ui::Animate(g, L"Scale.Y", motion::kStartEnterScale, 1, delay, motion::kStartEnterScaleMs);
        ui::Animate(g, L"Opacity", 0, 1, delay, motion::kStartEnterFadeMs, true);
    }
}

bool StartMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_layer || !g_open) return false;
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {   // back to the last app [C]
            CloseStart(true);
            ui::RestoreForeground();
            return true;
        }
        return false;
    case WM_ACTIVATE:   // another app came forward (Alt+Tab, Windows' Start, a click on the taskbar): Start goes
        g_active = LOWORD(wp) != WA_INACTIVE;
        if (!g_active && !ui::IsOurs(reinterpret_cast<HWND>(lp))) CloseStart(true);
        return false;
    }
    return false;
}
}   // namespace

void WarmStart(HWND app) {
    g_app = app;
    const LoadedLayout l = LoadLayout(LayoutPath());
    g_layout = l.layout;
    g_firstRun = !l.existed || l.broken;   // a broken file was set aside: start again from the first-run pins
    g_layoutUnreadable = l.unreadable;
    RefreshApps(app, PinnedIds());
}

void OnAppsChanged() {
    const auto apps = Apps();
    if (g_firstRun && !apps->empty()) {
        std::vector<AppName> names;
        for (const App& a : *apps) names.push_back({a.id, a.name});
        g_layout = FirstRunLayout(names);
        g_firstRun = false;
        if (!g_layoutUnreadable) SaveLayout(LayoutPath(), g_layout);
        Log("start: first run, %zu tiles pinned", g_layout.groups[0].tiles.size());
        RefreshApps(g_app, PinnedIds());   // their icons
        return;
    }
    // Every opening asks for a fresh list, which arrives about a second later. Redraw only if a pinned tile changed, so
    // the keyboard's tile and a press carry on.
    const auto same = [&](const std::wstring& id) {
        const App *was = FindApp(*g_drawn, id), *now = FindApp(*apps, id);
        if (!was || !now) return was == now;
        return was->name == now->name && was->tileColor == now->tileColor && was->icon.Empty() == now->icon.Empty();
    };
    const std::vector<std::wstring> ids = PinnedIds();
    if (g_open && !std::all_of(ids.begin(), ids.end(), same)) RedrawStart();
}

void RedrawStart() {
    if (!g_open) return;
    Build(g_monitor);
    g_tracker.TryUpdatePosition({std::min(g_position, g_tracker.MaxPosition().x), 0, 0});
}

void RelayoutStart() {
    if (!g_open) return;
    g_monitor = MonitorFromWindow(g_layer->Hwnd(), MONITOR_DEFAULTTONEAREST);
    RedrawStart();
    g_layer->Place(g_monitor, {0, 0, g_mon.w, g_mon.h}, ui::StartScale());
}

void OpenStart(HMONITOR m) {
    if (g_open) return;
    const auto start = std::chrono::steady_clock::now();
    ui::RememberForeground();
    CloseCharms(true);   // the bar or pane gives way (the Start charm opens Start)
    Build(m);
    ++g_generation;
    g_layer->Place(m, {0, 0, g_mon.w, g_mon.h}, ui::StartScale());
    g_tracker.TryUpdatePosition({0, 0, 0});   // Start reopens scrolled to the start [C]
    g_position = 0;
    Enter();
    const bool keyboard = g_layer->Show(true);
    g_active = keyboard;   // its WM_ACTIVATE came before g_open, so StartMessage skipped it
    ui::SetForegroundHome(g_layer->Hwnd());
    RaiseEdges();
    g_open = true;
    RefreshApps(g_app, PinnedIds());   // fresh for the next opening
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    Log("start: open in %.1f ms%s", ms, keyboard ? "" : "; Windows refused it the keyboard");
}

void CloseStart(bool animate) {
    if (!g_open) return;
    g_open = false;
    g_active = false;
    ui::SetForegroundHome(nullptr);
    const unsigned generation = ++g_generation;
    if (!animate) {
        g_layer->Hide();
        return;
    }
    ui::Then(
        [] {
            g_stage.CenterPoint({g_mon.w / 2, g_mon.h / 2, 0});
            ui::Animate(g_stage, L"Opacity", 1, 0, 0, motion::kStartExitTilesMs, true);
            ui::Animate(g_stage, L"Scale.X", 1, motion::kStartExitScale, 0, motion::kStartExitTilesMs);
            ui::Animate(g_stage, L"Scale.Y", 1, motion::kStartExitScale, 0, motion::kStartExitTilesMs);
            ui::Animate(g_header, L"Opacity", 1, 0, 0, motion::kStartExitTitleMs, true);
            ui::Animate(g_background, L"Opacity", 1, 0, motion::kStartExitBackgroundDelayMs, motion::kStartExitBackgroundMs, true);
        },
        [generation] {
            if (generation == g_generation) g_layer->Hide();   // not opened again meanwhile
        });
}

void StartToggle(HMONITOR monitor) {
    if (g_open) {
        CloseStart(true);
        ui::RestoreForeground();
    } else {
        OpenStart(monitor);
    }
}

void StartForeground(HWND w) {   // Start that Windows refused the foreground, or that a pane covers, gets no WM_ACTIVATE
    if (g_open && !g_active && w && !ui::IsOurs(w) && !PaneKept()) CloseStart(true);
}
