#include "start.h"
#include <winrt/Windows.UI.Composition.Interactions.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "account.h"
#include "actions.h"
#include "app.h"
#include "apps.h"
#include "charms.h"
#include "corners.h"
#include "edges.h"
#include "files.h"
#include "images.h"
#include "launch.h"
#include "look.h"
#include "menu.h"
#include "motion.h"
#include "pan_velocity.h"
#include "pane.h"
#include "power.h"
#include "splash.h"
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
wuc::ContainerVisual g_header{nullptr};               // "Start", and the top right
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

constexpr float kTapSlop = 8;               // a press that moved less is a tap; more is a pan [C]
constexpr float kWheelVelocity = 900;       // DIP/s per mouse-wheel notch: about 300 DIP of travel [C]
constexpr float kTouchpadDip = 0.6f;        // DIP per wheel unit for a precision touchpad's fine steps [C]

struct PressState {                         // the one pointer down on Start
    bool down = false;
    UINT32 id = 0;
    POINTER_INPUT_TYPE type = PT_POINTER;
    D2D1_POINT_2F at{};                     // where it went down, Start DIPs
    float startPosition = 0;                // the tracker's position then
    bool panning = false;
    int tile = -1;                          // the pressed tile, or -1; -2 - i: the button i (g_buttons)
} g_press;
PanVelocity g_velocity;
int g_focus = -1;                                // the keyboard's tile, or -1
wuc::SpriteVisual g_frame{nullptr};              // its frame, inside g_scroll

void ShowFocus() {
    if (g_frame) g_scroll.Children().Remove(g_frame);
    g_frame = nullptr;
    if (g_focus < 0 || size_t(g_focus) >= g_tiles.size()) return;
    const D2D1_RECT_F r = g_tiles[size_t(g_focus)].rect;
    const float w = r.right - r.left + 8, h = r.bottom - r.top + 8;
    g_frame = ui::Sprite(w, h, g_mon.scale, [w, h](ID2D1DeviceContext* dc) {   // 2 DIP, 2 DIP outside the tile
        ui::FillRect(dc, {0, 0, w, 2}, look::kText);
        ui::FillRect(dc, {0, h - 2, w, h}, look::kText);
        ui::FillRect(dc, {0, 0, 2, h}, look::kText);
        ui::FillRect(dc, {w - 2, 0, w, h}, look::kText);
    });
    g_frame.Offset({ui::Snap(r.left - 4, g_mon.scale), ui::Snap(r.top - 4, g_mon.scale), 0});
    g_scroll.Children().InsertAtTop(g_frame);
    // scroll it into view, keeping the page margin
    if (r.left - g_position < look::kStartLeft) g_tracker.TryUpdatePosition({r.left - look::kStartLeft, 0, 0});
    else if (r.right - g_position > g_mon.w - look::kStartLeft)
        g_tracker.TryUpdatePosition({r.right - (g_mon.w - look::kStartLeft), 0, 0});
}

void MoveFocus(WPARAM key) {   // to the nearest tile that way: distance along it, plus twice the distance across
    if (g_tiles.empty()) return;
    if (g_focus < 0) {
        g_focus = 0;
        ShowFocus();
        return;
    }
    const auto centre = [](const D2D1_RECT_F& r) { return D2D1_POINT_2F{(r.left + r.right) / 2, (r.top + r.bottom) / 2}; };
    const D2D1_RECT_F current = g_tiles[size_t(g_focus)].rect;
    const D2D1_POINT_2F from = centre(current);
    int best = -1;
    float bestScore = 0;
    for (size_t i = 0; i < g_tiles.size(); ++i) {
        const D2D1_POINT_2F c = centre(g_tiles[i].rect);
        const D2D1_RECT_F& r = g_tiles[i].rect;
        const bool past = key == VK_RIGHT  ? r.left >= current.right
                          : key == VK_LEFT ? r.right <= current.left
                          : key == VK_DOWN ? r.top >= current.bottom
                                           : r.bottom <= current.top;
        if (!past) continue;   // wholly that way, so Left never lands on a tile below
        const float dx = c.x - from.x, dy = c.y - from.y;
        const float along = key == VK_RIGHT ? dx : key == VK_LEFT ? -dx : key == VK_DOWN ? dy : -dy;
        const float across = key == VK_RIGHT || key == VK_LEFT ? std::abs(dy) : std::abs(dx);
        const float score = along + 2 * across;
        if (best < 0 || score < bestScore) best = int(i), bestScore = score;
    }
    if (best >= 0) g_focus = best;
    ShowFocus();
}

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
        dc->Clear(D2D1::ColorF(color & 0xFFFFFF));   // all of it: 150 DIP can end in mid-pixel, where FillRect would blend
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

struct Button {   // something at the top right: not scrolled, pressed like a tile
    D2D1_RECT_F rect;
    std::function<void()> invoke;
    wuc::SpriteVisual visual{nullptr};
};
std::vector<Button> g_buttons;

int ButtonAt(D2D1_POINT_2F p) {
    for (size_t i = 0; i < g_buttons.size(); ++i) {
        const D2D1_RECT_F& r = g_buttons[i].rect;
        if (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom) return int(i);
    }
    return -1;
}

void AddButton(D2D1_RECT_F r, std::function<void()> invoke, const ui::DrawFn& draw) {
    const wuc::SpriteVisual v = ui::Sprite(r.right - r.left, r.bottom - r.top, g_mon.scale, draw);
    v.Offset({ui::Snap(r.left, g_mon.scale), ui::Snap(r.top, g_mon.scale), 0});
    g_header.Children().InsertAtTop(v);
    g_buttons.push_back({r, std::move(invoke), v});
}

void AddTopRight() {   // spec 9.5: the user's name and picture (Lock, Sign out), Power, Search
    const float top = look::kStartButtonsTop, b = look::kStartButton, gap = look::kStartButtonGap;
    const float searchLeft = g_mon.w - look::kStartButtonsRight - b, powerLeft = searchLeft - gap - b;
    const float pictureLeft = powerLeft - look::kAccountGap - b;
    const HMONITOR m = g_monitor;
    AddButton({searchLeft, top, searchLeft + b, top + b}, [m] {
        CloseStart(true);
        Do(Action::Search, m);
    }, [b](ID2D1DeviceContext* dc) { ui::Glyph(dc, glyph::kSearch, 20, {0, 0, b, b}, look::kText); });
    const D2D1_RECT_F power{powerLeft, top, powerLeft + b, top + b};
    AddButton(power, [m, power] {
        const HWND start = g_layer->Hwnd();
        OpenMenu(m, ui::StartScale(), power, true, PowerMenu(start), start, [] { CloseStart(true); });
    }, [b](ID2D1DeviceContext* dc) { ui::Glyph(dc, glyph::kPower, 20, {0, 0, b, b}, look::kText); });
    const auto account = CurrentAccount();
    // as wide as the name, so its menu opens under the name and not far to its left
    const float nameW = std::min(std::ceil(ui::TextWidth(account->name, look::kUserName, DWRITE_FONT_WEIGHT_LIGHT)), look::kUserNameWidth);
    const float nameLeft = pictureLeft - 12 - nameW;
    const D2D1_RECT_F user{nameLeft, top, pictureLeft + b, top + b};
    AddButton(user, [m, user] {
        const HWND start = g_layer->Hwnd();
        OpenMenu(m, ui::StartScale(), user, true,
                 {{L"Lock", PowerLock}, {L"Sign out", PowerSignOut}}, start,
                 [] { CloseStart(true); });
    }, [account, b, w = user.right - user.left](ID2D1DeviceContext* dc) {
        ui::Text(dc, account->name, look::kUserName, DWRITE_FONT_WEIGHT_LIGHT, {0, 0, w - b - 12, b}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        const D2D1_RECT_F pic{w - b, 0, w, b};
        winrt::com_ptr<ID2D1EllipseGeometry> circle;   // the picture in a circle (it is a square JPEG)
        winrt::com_ptr<ID2D1Factory> factory;
        dc->GetFactory(factory.put());
        factory->CreateEllipseGeometry(D2D1::Ellipse({w - b / 2, b / 2}, b / 2, b / 2), circle.put());
        winrt::com_ptr<ID2D1Layer> layer;
        dc->CreateLayer(layer.put());
        dc->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), circle.get()), layer.get());
        if (!account->picture.Empty()) ui::Bitmap(dc, account->picture, pic);
        else ui::FillRect(dc, pic, look::kDimText);
        dc->PopLayer();
    });
}

std::mutex g_wallpaperLock;
const auto g_noWallpaper = std::make_shared<const Pixels>();
std::shared_ptr<const Pixels> g_wallpaper = g_noWallpaper;   // decoded at a monitor's pixel size
std::atomic<unsigned> g_wallpaperLoad{0};   // the newest load: an older one that finishes later is dropped
int g_wallpaperW = 0, g_wallpaperH = 0;     // the size the newest load was asked for (UI thread)
std::shared_ptr<const Pixels> g_shown;       // the wallpaper g_background shows; null: the plain colour

std::shared_ptr<const Pixels> Wallpaper() {
    const std::lock_guard lock(g_wallpaperLock);
    return g_wallpaper;
}

void LoadWallpaper(int w, int h) {   // on a worker thread; posts kStartImagesMessage
    g_wallpaperW = w, g_wallpaperH = h;
    std::thread([w, h, load = ++g_wallpaperLoad, notify = g_app] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // WIC
        auto loaded = g_noWallpaper;
        try {
            wchar_t path[MAX_PATH] = L"";
            Pixels p;
            if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) && path[0]) p = LoadImageFile(path, w, h);
            if (p.Empty()) Log("start: no wallpaper to show (%ls)", path);
            loaded = std::make_shared<const Pixels>(std::move(p));
        } catch (...) {   // out of memory, say (std::bad_alloc): the plain colour
            Log("start: can't load the wallpaper");
        }
        {
            const std::lock_guard lock(g_wallpaperLock);
            if (load == g_wallpaperLoad) g_wallpaper = std::move(loaded);
        }
        PostMessageW(notify, kStartImagesMessage, 0, 0);
        CoUninitialize();
    }).detach();
}

// The wallpaper, if it is wanted and has arrived at this monitor's size.
std::shared_ptr<const Pixels> WallpaperToShow() {
    const auto wallpaper = Wallpaper();
    const bool fits = wallpaper->w == g_mon.px.right - g_mon.px.left && wallpaper->h == g_mon.px.bottom - g_mon.px.top;
    return CurrentSettings().startWallpaper && fits ? wallpaper : nullptr;
}

// What lies under everything else: g_shown under a wash of the background colour, or the colour alone.
wuc::SpriteVisual Background() {
    const uint32_t color = CurrentSettings().startBackground;
    if (!g_shown) return ui::Fill(g_mon.w, g_mon.h, color);
    const uint32_t wash = look::kWallpaperWash << 24 | (color & 0xFFFFFF);
    return ui::Sprite(g_mon.w, g_mon.h, g_mon.scale, [wallpaper = g_shown, wash, w = g_mon.w, h = g_mon.h](ID2D1DeviceContext* dc) {
        ui::Bitmap(dc, *wallpaper, {0, 0, w, h});
        ui::FillRect(dc, {0, 0, w, h}, wash);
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
    g_focus = -1;
    g_frame = nullptr;
    g_press.tile = -1;   // a press caught by a rebuild launches nothing; a pan carries on

    const int pxW = g_mon.px.right - g_mon.px.left, pxH = g_mon.px.bottom - g_mon.px.top;
    if (s.startWallpaper && (g_wallpaperW != pxW || g_wallpaperH != pxH)) LoadWallpaper(pxW, pxH);   // shown when it arrives
    g_shown = WallpaperToShow();
    g_background = Background();
    g_page.Children().InsertAtTop(g_background);
    g_header = c.CreateContainerVisual();
    const wuc::SpriteVisual title = ui::Sprite(400, look::kStartTitleHeight, scale, [](ID2D1DeviceContext* dc) {
        ui::Text(dc, L"Start", look::kStartTitle, DWRITE_FONT_WEIGHT_LIGHT, {0, 0, 400, look::kStartTitleHeight}, look::kText);
    });
    title.Offset({ui::Snap(look::kStartLeft, scale), ui::Snap(look::kStartTitleTop, scale), 0});
    g_header.Children().InsertAtTop(title);
    g_page.Children().InsertAtTop(g_header);
    g_buttons.clear();
    AddTopRight();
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

int TileAt(D2D1_POINT_2F p) {   // the tile under a point (Start DIPs), with the tiles scrolled by the tracker
    const float x = p.x + g_position;
    for (size_t i = 0; i < g_tiles.size(); ++i) {
        const D2D1_RECT_F& r = g_tiles[i].rect;
        if (x >= r.left && x < r.right && p.y >= r.top && p.y < r.bottom) return int(i);
    }
    return -1;
}

void Unpress() {
    if (g_press.tile >= 0 && size_t(g_press.tile) < g_tiles.size()) ui::Press(g_tiles[size_t(g_press.tile)].visual, false);
    else if (g_press.tile <= -2) ui::Press(g_buttons[size_t(-2 - g_press.tile)].visual, false);
    g_press = {};
}

// What every closing changes at once. What moves is the caller's; so is running the result, which hides the layer
// unless Start has opened again.
std::function<void()> Leave(bool animate) {
    ResetStartCorner();
    g_open = false;
    g_active = false;
    Unpress();
    CloseMenu(animate);
    ui::SetForegroundHome(nullptr);
    return [generation = ++g_generation] {
        if (generation == g_generation) g_layer->Hide();
    };
}

void ExitTiles() {   // the closing's motion, but for the background
    g_stage.CenterPoint({g_mon.w / 2, g_mon.h / 2, 0});
    ui::Animate(g_stage, L"Opacity", 1, 0, 0, motion::kStartExitTilesMs, true);
    ui::Animate(g_stage, L"Scale.X", 1, motion::kStartExitScale, 0, motion::kStartExitTilesMs);
    ui::Animate(g_stage, L"Scale.Y", 1, motion::kStartExitScale, 0, motion::kStartExitTilesMs);
    ui::Animate(g_header, L"Opacity", 1, 0, 0, motion::kStartExitTitleMs, true);
}

void InvokeTile(int i) {
    if (i < 0 || size_t(i) >= g_tiles.size()) return;
    const TileView tile = g_tiles[size_t(i)];
    const HMONITOR m = g_monitor;
    const auto apps = Apps();
    const App* app = tile.app == kDesktopTile ? nullptr : FindApp(*apps, tile.app);
    if (app && (CurrentSettings().tilesOpenNewWindow || !SwitchTo(*app, *apps))) {   // it starts: its tile becomes its splash
        const auto hide = Leave(true);
        ExitTiles();
        tile.visual.IsVisible(false);   // the splash's card takes its place
        const float scrolled = ui::Snap(g_position, g_mon.scale);
        OpenSplash(m, *app, apps, {tile.rect.left - scrolled, tile.rect.top, tile.rect.right - scrolled, tile.rect.bottom},
                   tile.visual, hide);   // Start's background stays until the card covers it
        return;
    }
    CloseStart(true);   // its 320 ms close plays while the app comes forward
    if (tile.app == kDesktopTile) Do(Action::Desktop, m);
    else if (!app) Log("start: %ls isn't installed any more", tile.app.c_str());
}

bool OnPointer(UINT msg, WPARAM wp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const D2D1_POINT_2F p = info ? g_layer->ToDip(pi.ptPixelLocation) : D2D1_POINT_2F{};
    switch (msg) {
    case WM_POINTERDOWN:
        CloseCharms(true);   // a press outside the bar, pane or menu closes it (spec 9.4); Start is ours, so they don't see it themselves
        if (!info || !IS_POINTER_FIRSTBUTTON_WPARAM(wp)) return true;   // a right click is Plan 4b's
        if (g_press.down) {   // a second finger; or the first one's release never came (the rule edges.cpp has)
            POINTER_INFO old{};
            if (id != g_press.id && GetPointerInfo(g_press.id, &old) && (old.pointerFlags & POINTER_FLAG_INCONTACT)) return true;
            Unpress();
        }
        if (const int b = ButtonAt(p); b >= 0) {
            g_press = {true, id, pi.pointerType, p, g_position, false, -2 - b};
            ui::Press(g_buttons[size_t(b)].visual, true);
            return true;
        }
        g_press = {true, id, pi.pointerType, p, g_position, false, TileAt(p)};
        if (g_focus >= 0) { g_focus = -1; ShowFocus(); }   // the pointer takes over from the keyboard
        if (pi.pointerType == PT_TOUCH || pi.pointerType == PT_PEN) {
            if (GetTickCount64() - g_movedMs < 100) g_press.tile = -1;   // still coasting: this touch only stops the tiles [C]
            g_tracker.TryUpdatePosition({g_position, 0, 0});   // a finger going down stops the inertia [C]
            g_velocity.Reset();
            g_velocity.Add(p.x, pi.dwTime);
        }
        if (g_press.tile >= 0) ui::Press(g_tiles[size_t(g_press.tile)].visual, true);
        return true;
    case WM_POINTERUPDATE:
        if (!g_press.down || id != g_press.id || !info) return false;
        if (g_press.type != PT_TOUCH && g_press.type != PT_PEN) return true;   // the mouse doesn't drag-scroll [C]
        if (g_press.tile <= -2) return true;   // nor does a press on a button
        g_velocity.Add(p.x, pi.dwTime);
        if (!g_press.panning && std::hypot(p.x - g_press.at.x, p.y - g_press.at.y) >= kTapSlop) {
            g_press.panning = true;
            g_press.at = p;   // pan from here, so the tiles don't jump by the slop
            if (g_press.tile >= 0) ui::Press(g_tiles[size_t(g_press.tile)].visual, false);
            g_press.tile = -1;
        }
        if (g_press.panning) g_tracker.TryUpdatePosition({g_press.startPosition - (p.x - g_press.at.x), 0, 0});
        return true;
    case WM_POINTERUP: {
        if (!g_press.down || id != g_press.id) return false;
        const PressState press = g_press;
        Unpress();
        if (IS_POINTER_CANCELED_WPARAM(wp)) return true;   // no tap, no fling
        // A finger or pen can lift past the slop with no update having reported it.
        const bool moved = (press.type == PT_TOUCH || press.type == PT_PEN) &&
                           std::hypot(p.x - press.at.x, p.y - press.at.y) >= kTapSlop;
        if (press.panning) {
            if (info) g_velocity.Add(p.x, pi.dwTime);   // a finger that stopped before lifting doesn't fling
            g_tracker.TryUpdatePositionWithAdditionalVelocity({-g_velocity.Velocity(), 0, 0});   // the fling
        } else if (press.tile <= -2 && info && ButtonAt(p) == -2 - press.tile) {
            const auto invoke = g_buttons[size_t(-2 - press.tile)].invoke;   // a copy: invoking may rebuild g_buttons
            invoke();
        } else if (press.tile >= 0 && info && !moved && TileAt(p) == press.tile) {
            InvokeTile(press.tile);
        }
        return true;
    }
    case WM_POINTERCAPTURECHANGED:
        if (g_press.down && id == g_press.id) Unpress();
        return true;
    }
    return false;
}

void OnWheel(UINT msg, WPARAM wp) {   // WM_POINTERWHEEL / HWHEEL (and the WM_MOUSE* ones, in case)
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);
    const float sign = (msg == WM_POINTERWHEEL || msg == WM_MOUSEWHEEL) ? -1.0f : 1.0f;   // wheel down, tilt right: right
    if (delta % WHEEL_DELTA == 0)
        g_tracker.TryUpdatePositionWithAdditionalVelocity({sign * float(delta / WHEEL_DELTA) * kWheelVelocity, 0, 0});
    else
        g_tracker.TryUpdatePositionBy({sign * float(delta) * kTouchpadDip, 0, 0});   // a touchpad's fine steps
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
        if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN) {
            MoveFocus(wp);
            return true;
        }
        if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            InvokeTile(g_focus);
            return true;
        }
        return false;
    case WM_ACTIVATE:   // another app came forward (Alt+Tab, Windows' Start, a click on the taskbar): Start goes
        g_active = LOWORD(wp) != WA_INACTIVE;
        if (!g_active && !ui::IsOurs(reinterpret_cast<HWND>(lp))) CloseStart(true);
        return false;
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        return OnPointer(msg, wp);
    case WM_POINTERWHEEL:
    case WM_POINTERHWHEEL:
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        OnWheel(msg, wp);
        return true;
    }
    return false;
}

std::unique_ptr<ui::Layer> g_tip;   // never takes the foreground; a click on it opens or leaves Start
HMONITOR g_tipMonitor = nullptr;
bool g_tipPressed = false;          // the first button went down on the tip

// In Windows' DIPs. The taskbar's window keeps its height while the taskbar is hidden. Nothing here waits on Explorer.
float TaskbarHeight() {
    const HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    const UINT dpi = bar ? GetDpiForWindow(bar) : 0;
    RECT r;
    if (!dpi || !GetWindowRect(bar, &r)) return look::kStartTip;
    const float h = float(r.bottom - r.top) * 96.0f / float(dpi);
    return h >= 24 && h <= 96 ? h : look::kStartTip;   // out of range: not a taskbar along the bottom
}

bool TipMessage(UINT msg, WPARAM wp, LPARAM, LRESULT&) {
    switch (msg) {
    case WM_POINTERUP: {   // the click landed on our window, so Windows lets us take the foreground
        const bool click = g_tipPressed && !IS_POINTER_CANCELED_WPARAM(wp);
        g_tipPressed = false;
        POINTER_INFO info;
        RECT tip;
        if (!click || !GetPointerInfo(GET_POINTERID_WPARAM(wp), &info) || !GetWindowRect(g_tip->Hwnd(), &tip) ||
            !PtInRect(&tip, info.ptPixelLocation))
            return true;   // released off the tip: nothing, as every other pressed item
        const HMONITOR m = g_tipMonitor;
        ResetStartCorner();   // hides the tip; the corner waits for the cursor to leave
        StartToggle(m);
        return true;
    }
    case WM_POINTERDOWN:
        g_tipPressed = IS_POINTER_FIRSTBUTTON_WPARAM(wp);   // a right click does nothing
        return true;
    }
    return false;
}
}   // namespace

void WarmStart(HWND app) {
    g_app = app;
    ReloadStartWallpaper();
    const LoadedLayout l = LoadLayout(LayoutPath());
    g_layout = l.layout;
    g_firstRun = !l.existed || l.broken;   // a broken file was set aside: start again from the first-run pins
    g_layoutUnreadable = l.unreadable;
    RefreshApps(app, PinnedIds());
    LoadAccount(app);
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

void ReloadStartWallpaper() {   // at the size of the monitor Start last opened on (the primary before that)
    if (!CurrentSettings().startWallpaper || !g_app) return;
    const ui::Monitor m = ui::MonitorOf(g_monitor ? g_monitor : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), 1);
    LoadWallpaper(m.px.right - m.px.left, m.px.bottom - m.px.top);
}

void OnStartImages() {   // only the background: an opening's slide, the keyboard's tile and a press carry on
    if (!g_open) return;
    auto next = WallpaperToShow();
    if (next == g_shown) return;
    g_shown = std::move(next);
    const wuc::SpriteVisual background = Background();
    g_page.Children().InsertAtBottom(background);
    g_page.Children().Remove(g_background);
    g_background = background;
}

void RelayoutStart() {
    if (!g_open) return;
    g_monitor = MonitorFromWindow(g_layer->Hwnd(), MONITOR_DEFAULTTONEAREST);
    RedrawStart();
    g_layer->Place(g_monitor, {0, 0, g_mon.w, g_mon.h}, ui::StartScale());
}

void OpenStart(HMONITOR m) {
    ResetStartCorner();
    if (g_open) return;
    const auto start = std::chrono::steady_clock::now();
    ui::SetForegroundHome(nullptr);   // a splash's: an app that came forward under it is the one to remember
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
    CloseSplash(false);   // now that Start covers it: hidden with the foreground, it would let an app come forward
    RefreshApps(g_app, PinnedIds());   // fresh for the next opening
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    Log("start: open in %.1f ms%s", ms, keyboard ? "" : "; Windows refused it the keyboard");
}

void CloseStart(bool animate) {
    if (!animate) CloseSplash(false);   // everything of Start's goes, also when only a splash is left of it
    if (!g_open) return;
    const auto hide = Leave(animate);
    if (!animate) {
        hide();
        return;
    }
    ui::Then(
        [] {
            ExitTiles();
            ui::Animate(g_background, L"Opacity", 1, 0, motion::kStartExitBackgroundDelayMs, motion::kStartExitBackgroundMs, true);
        },
        hide);
}

bool StartOpen() { return g_open; }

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

LONG ShowStartTip(HMONITOR m) {
    if (!g_tip) g_tip = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, TipMessage);
    g_tipMonitor = m;
    const ui::Monitor mon = ui::MonitorOf(m, 1);   // Windows' DIPs, like the corner zones
    const LONG px = std::lround(TaskbarHeight() * mon.scale);
    const float s = float(px) / mon.scale, logo = s * look::kStartTipLogo, pad = (s - logo) / 2;
    const uint32_t accent = CurrentSettings().startAccent;
    g_tip->Root().Children().RemoveAll();
    const wuc::SpriteVisual box = ui::Sprite(s, s, mon.scale, [=](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, s, s}, accent);
        ui::StartLogo(dc, {0, 0, s, s}, logo, look::kStartTipLogoColor);
    });
    box.Children().InsertAtTop(ui::Shine(s, s, mon.scale, {pad, pad, pad + logo, pad + logo}, [=](ID2D1DeviceContext* dc) {
        ui::StartLogo(dc, {0, 0, s, s}, logo, look::kText);
    }));
    const float top = ui::Snap(mon.h - s, mon.scale);
    box.Offset({0, top, 0});   // Place keeps monitor positions: the sprite sits where the window is
    g_tip->Root().Children().InsertAtTop(box);
    g_tip->Place(m, {0, top, s, mon.h}, 1);
    g_tip->Show(false);   // above the taskbar, which shows itself when the cursor reaches the bottom edge
    return px;
}

void HideStartTip() {
    if (!g_tip) return;
    g_tip->Hide();
    g_tip->Root().Children().RemoveAll();   // and the shine stops; the next showing starts its own
}
