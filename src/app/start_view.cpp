#include "start_view.h"
#include <algorithm>
#include <cmath>
#include <compare>
#include <map>
#include <utility>
#include "account.h"
#include "actions.h"
#include "app.h"
#include "apps_page.h"
#include "apps_view.h"
#include "files.h"
#include "look.h"
#include "menu.h"
#include "motion.h"
#include "new_apps.h"
#include "power.h"
#include "scroller.h"
#include "start.h"
#include "start_background.h"
#include "start_grid.h"
#include "start_zoom.h"
#include "tile_color.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

std::unique_ptr<ui::Layer> g_layer;
wuc::ContainerVisual g_page{nullptr};                 // everything Start shows
wuc::ContainerVisual g_header{nullptr};               // the top right, and both pages' titles and buttons:
wuc::ContainerVisual g_tilesHeader{nullptr}, g_appsHeader{nullptr};   // each goes along with its page
wuc::ContainerVisual g_stage{nullptr};                // the pages' static stage: it shrinks as Start closes
wuc::ContainerVisual g_tilesPage{nullptr};            // inside it, beside AppsVisual(): Start's own page
wuc::ContainerVisual g_picture{nullptr};              // inside that: what BuildZoom scales
wuc::ContainerVisual g_scroll{nullptr};               // the tiles; TilesScroller() moves it
std::vector<GroupView> g_groups;                      // inside g_scroll; the opening slides each in
std::vector<TileView> g_tiles;
std::vector<Button> g_buttons;
std::shared_ptr<const std::vector<App>> g_drawn;      // the app list the tiles were drawn from
HMONITOR g_monitor = nullptr;
ui::Monitor g_mon{};
StartLayout g_layout;

struct TileLook {   // all that a tile's drawing shows
    TileSize size;
    float w, h, scale;
    uint32_t color;                       // the app's own, or the accent
    bool desktop;                         // our own tile: a glyph instead of an icon
    std::wstring name;                    // empty on a small tile
    std::shared_ptr<const Pixels> icon;   // null until loaded. Held, so another icon never gets its address
    auto operator<=>(const TileLook&) const = default;
};
std::map<TileLook, ui::Drawing> g_drawings;           // the shown tiles', for the next build. Twins share one

void Create(const ui::Layer::Handler& handler) {
    g_layer = std::make_unique<ui::Layer>(0, handler);
    const BOOL off = FALSE;   // Windows' own press-and-hold square: a hold is ours (the tile's menu)
    for (const FEEDBACK_TYPE feedback : {FEEDBACK_TOUCH_PRESSANDHOLD, FEEDBACK_PEN_PRESSANDHOLD})
        if (!SetWindowFeedbackSetting(g_layer->Hwnd(), feedback, 0, sizeof off, &off))
            Log("start: Windows' press-and-hold feedback stays on (error %lu)", GetLastError());
    const wuc::Compositor c = ui::Compositor();
    g_page = c.CreateContainerVisual();
    g_layer->Root().Children().InsertAtTop(g_page);
    g_stage = c.CreateContainerVisual();
    g_tilesPage = c.CreateContainerVisual();
    g_stage.Children().InsertAtTop(g_tilesPage);
    g_stage.Children().InsertAtTop(AppsVisual());
    g_picture = c.CreateContainerVisual();
    g_tilesPage.Children().InsertAtTop(g_picture);
    g_scroll = c.CreateContainerVisual();
    g_picture.Children().InsertAtTop(g_scroll);
}

wuc::SpriteVisual TileSprite(const Tile& tile, const App* app, float w, float h, uint32_t accent) {
    const bool named = tile.size != TileSize::Small;   // small tiles show no name (Windows 8.1)
    const TileLook look{.size = tile.size, .w = w, .h = h, .scale = g_mon.scale,
                        .color = app && app->tileColor ? app->tileColor : accent,
                        .desktop = !app,
                        .name = !named ? L"" : app ? app->name : L"Desktop",
                        .icon = app ? app->icon : nullptr};
    return ui::Sprite(w, h, look.scale, [&look, named](ID2D1DeviceContext* dc) {   // shows nothing that isn't in `look`
        dc->Clear(D2D1::ColorF(look.color & 0xFFFFFF));   // all of it: 150 DIP can end in mid-pixel, where FillRect would blend
        const float icon = !named ? look::kIconSmall : look.size == TileSize::Large ? look::kIconLarge : look::kIconMedium;
        const float y = (look.h - icon) / 2 - (named ? 8 : 0);
        const D2D1_RECT_F box{(look.w - icon) / 2, y, (look.w + icon) / 2, y + icon};
        if (look.icon) ui::Bitmap(dc, *look.icon, box);
        else if (look.desktop) ui::Glyph(dc, glyph::kDesktop, icon * 0.75f, box, look::kText);
        if (named)
            ui::Text(dc, look.name, look::kTileName, DWRITE_FONT_WEIGHT_SEMI_LIGHT,
                     {look::kTilePad, look.h - look::kTileNameHeight, look.w - look::kTilePad, look.h - 4}, TileTextColor(look.color),
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }, &g_drawings[look]);
}

void AddTitle(const wuc::ContainerVisual& header, const wchar_t* text) {
    const wuc::SpriteVisual title = ui::Sprite(400, look::kStartTitleHeight, g_mon.scale, [text](ID2D1DeviceContext* dc) {
        ui::Text(dc, text, look::kStartTitle, DWRITE_FONT_WEIGHT_LIGHT, {0, 0, 400, look::kStartTitleHeight}, look::kText);
    });
    title.Offset({ui::Snap(look::kStartLeft, g_mon.scale), ui::Snap(look::kStartTitleTop, g_mon.scale), 0});
    header.Children().InsertAtTop(title);
}

void AddButton(Button::Where where, D2D1_RECT_F r, std::function<void()> invoke, const ui::DrawFn& draw) {
    const wuc::SpriteVisual v = ui::Sprite(r.right - r.left, r.bottom - r.top, g_mon.scale, draw);
    v.Offset({ui::Snap(r.left, g_mon.scale), ui::Snap(r.top, g_mon.scale), 0});
    (where == Button::Tiles ? g_tilesHeader : where == Button::Apps ? g_appsHeader : g_header).Children().InsertAtTop(v);
    if (where == Button::Tiles) ShowInNormalView(v);
    if (where == Button::Apps) GoWithLetters(v, false);
    g_buttons.push_back({where, r, std::move(invoke), v});
}

void AddTopRight() {   // spec 9.5: the user's name and picture (Lock, Sign out), Power, Search
    const float top = look::kStartButtonsTop, b = look::kStartButton, gap = look::kStartButtonGap;
    const float searchLeft = g_mon.w - look::kStartButtonsRight - b, powerLeft = searchLeft - gap - b;
    const float pictureLeft = powerLeft - look::kAccountGap - b;
    const HMONITOR m = g_monitor;
    AddButton(Button::Always, {searchLeft, top, searchLeft + b, top + b}, [m] { Do(Action::Search, m); },   // over Start, which stays [U]
              [b](ID2D1DeviceContext* dc) { ui::Glyph(dc, glyph::kSearch, 20, {0, 0, b, b}, look::kText); });
    const D2D1_RECT_F power{powerLeft, top, powerLeft + b, top + b};
    AddButton(Button::Always, power, [m, power] {
        const HWND start = g_layer->Hwnd();
        OpenMenu(m, ui::StartScale(), power, true, PowerMenu(start), start, StartLostForeground);
    }, [b](ID2D1DeviceContext* dc) { ui::Glyph(dc, glyph::kPower, 20, {0, 0, b, b}, look::kText); });
    const auto account = CurrentAccount();
    // as wide as the name, so its menu opens under the name and not far to its left
    const float nameW = std::min(std::ceil(ui::TextWidth(account->name, look::kUserName, DWRITE_FONT_WEIGHT_LIGHT)), look::kUserNameWidth);
    const float nameLeft = pictureLeft - 12 - nameW;
    const D2D1_RECT_F user{nameLeft, top, pictureLeft + b, top + b};
    AddButton(Button::Always, user, [m, user] {
        const HWND start = g_layer->Hwnd();
        OpenMenu(m, ui::StartScale(), user, true,
                 {{L"Lock", PowerLock}, {L"Sign out", PowerSignOut}}, start,
                 StartLostForeground);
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

void AddZoomButton(Button::Where where, std::function<void()> zoomOut) {   // bottom right, as Windows 8.1's; each page has its own
    const float b = look::kStartButton, right = g_mon.w - look::kZoomButtonEdge, bottom = g_mon.h - look::kZoomButtonEdge;
    AddButton(where, {right - b, bottom - b, right, bottom}, std::move(zoomOut),
              [b](ID2D1DeviceContext* dc) { ui::Glyph(dc, glyph::kMinus, 20, {0, 0, b, b}, look::kDimText); });
}

void AddArrows(const std::function<void(bool toApps)>& turnPage) {   // bottom left, as Windows 8.1's: each where the other one is
    const auto snap = [](float dip) { return ui::Snap(dip, g_mon.scale); };   // the ring lies on whole pixels
    const float ring = snap(look::kArrowRing), reach = snap(look::kArrowReach), b = reach + ring + reach;
    const float left = snap(look::kStartLeft) - reach, bottom = snap(g_mon.h - look::kArrowBottom) + reach;
    const auto arrow = [ring, middle = b / 2](ID2D1DeviceContext* dc, wchar_t symbol) {
        ui::Ring(dc, {middle, middle}, ring, look::kArrowLine, look::kText);
        ui::Symbol(dc, symbol, look::kArrow, {middle, middle}, look::kText);
    };
    const int count = NewAppCount();
    const std::wstring news = !count ? L"" : count == 1 ? L"1 new app installed" : std::to_wstring(count) + L" new apps installed";
    const float text = reach + ring + look::kNewAppsGap;
    const float w = count ? text + std::ceil(ui::TextWidth(news, look::kNewApps, DWRITE_FONT_WEIGHT_SEMI_LIGHT)) : b;
    AddButton(Button::Tiles, {left, bottom - b, left + w, bottom}, [turnPage] { turnPage(true); }, [&](ID2D1DeviceContext* dc) {
        arrow(dc, glyph::kDown);
        ui::Text(dc, news, look::kNewApps, DWRITE_FONT_WEIGHT_SEMI_LIGHT, {text, -look::kNewAppsUp, w, b - look::kNewAppsUp}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
    AddButton(Button::Apps, {left, bottom - b, left + b, bottom}, [turnPage] { turnPage(false); },
              [arrow](ID2D1DeviceContext* dc) { arrow(dc, glyph::kUp); });
}

void AddSort() {   // beside the title "Apps": the order of its rows, and a menu to change it
    const bool byDate = CurrentSettings().appsByDate;
    const wchar_t* text = byDate ? L"by date installed" : L"by name";
    const float textW = std::ceil(ui::TextWidth(text, look::kAppSort, DWRITE_FONT_WEIGHT_SEMI_LIGHT)), b = look::kStartButton;
    const float arrow = textW + look::kAppSortArrowGap, w = arrow + look::kAppSortArrow;
    float left = look::kStartLeft + std::ceil(ui::TextWidth(L"Apps", look::kStartTitle, DWRITE_FONT_WEIGHT_LIGHT)) + look::kAppSortGap;
    float top = look::kAppSortTop;
    if (std::any_of(g_buttons.begin(), g_buttons.end(), [&](const Button& x) { return x.where == Button::Always && x.rect.left < left + w; })) {
        left = look::kStartLeft;   // a narrow screen: the user's name is there already, so under the title
        top = look::kStartTop - b;
    }
    const D2D1_RECT_F r{left, top, left + w, top + b};
    AddButton(Button::Apps, r, [m = g_monitor, r, byDate] {
        OpenMenu(m, ui::StartScale(), r, true,
                 {{L"by name", [] { SortAllApps(false); }, !byDate}, {L"by date installed", [] { SortAllApps(true); }, byDate}},
                 g_layer->Hwnd(), StartLostForeground);
    }, [=](ID2D1DeviceContext* dc) {
        ui::Text(dc, text, look::kAppSort, DWRITE_FONT_WEIGHT_SEMI_LIGHT, {0, 0, w, b}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        ui::Glyph(dc, glyph::kChevron, look::kAppSortArrow, {arrow - 4, 4, w + 4, b}, look::kText);   // a box wider than it, or it could be cut
    });
}
}   // namespace

// No wider than the monitor, and no more letters than fit there: a group of many tiles can be wider than a surface may be
// (16,384 px), and a name from an imported file can have any length.
wuc::SpriteVisual NameSprite(const std::wstring& name, float w) {
    w = std::min(w, g_mon.w);
    return ui::Sprite(w, look::kGroupNameHeight, g_mon.scale, [name = name.substr(0, 1000), w](ID2D1DeviceContext* dc) {
        ui::Text(dc, name, look::kGroupName, DWRITE_FONT_WEIGHT_SEMI_LIGHT, {0, 0, w, look::kGroupNameHeight}, look::kText);
    });
}

// Visuals are made fresh each time; a tile's drawing is kept as long as it shows the same.
void BuildView(HMONITOR m, const ui::Layer::Handler& handler, std::function<void()> zoomOut,
               std::function<void(bool toApps)> turnPage) {
    if (!g_layer) Create(handler);
    const wuc::Compositor c = ui::Compositor();
    const Settings& s = CurrentSettings();
    const auto apps = g_drawn = Apps();
    g_monitor = m;
    const float was = g_mon.scale;
    g_mon = ui::MonitorOf(m, ui::StartScale());
    const float scale = g_mon.scale;
    g_page.Children().RemoveAll();
    g_scroll.Children().RemoveAll();
    g_groups.clear();
    g_tiles.clear();
    if (scale != was) g_drawings.clear();   // none fits any more. The old tiles keep theirs: RedrawStart holds them until the new ones are there

    g_page.Children().InsertAtTop(BuildBackground());
    g_header = c.CreateContainerVisual();
    g_tilesHeader = c.CreateContainerVisual();
    g_appsHeader = c.CreateContainerVisual();
    g_header.Children().InsertAtTop(g_tilesHeader);
    g_header.Children().InsertAtTop(g_appsHeader);
    // Drawn at every build, before the tiles: that notices a lost graphics device before a kept drawing is used again.
    AddTitle(g_tilesHeader, L"Start");
    AddTitle(g_appsHeader, L"Apps");
    g_buttons.clear();
    AddTopRight();
    AddZoomButton(Button::Tiles, zoomOut);
    AddArrows(turnPage);
    AddSort();
    AddZoomButton(Button::Apps, std::move(zoomOut));
    CarryOnPage(g_tilesHeader, false);
    CarryOnPage(g_tilesPage, false);
    CarryOnPage(g_appsHeader, true);
    CarryOnPage(AppsVisual(), true);
    // The stage outlives a build: a close animation still running on it would win over these (as in ui::JumpX).
    for (const wchar_t* channel : {L"Opacity", L"Scale.X", L"Scale.Y"}) g_stage.StopAnimation(channel);
    g_stage.Scale({1, 1, 1});
    g_stage.Opacity(1);
    // It ends at the screen's top and bottom, also as it shrinks: beyond them lies the other page. At the sides more tiles show.
    g_stage.Clip(c.CreateRectangleClip(-g_mon.w, 0, 2 * g_mon.w, g_mon.h));
    g_page.Children().InsertAtTop(g_stage);
    g_page.Children().InsertAtTop(g_header);   // the pages pass below the top right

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
            const wuc::SpriteVisual label = NameSprite(name, g.width);
            label.Offset({0, ui::Snap(-look::kGroupNameAbove, scale), 0});
            ShowInNormalView(label);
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
            const size_t at = size_t(&tile - g_layout.groups[gi].tiles.data());
            g_tiles.push_back({{gi, at}, tile.app, {x, y, x + r.w, y + r.h}, sprite});
        }
        g_scroll.Children().InsertAtTop(group);
        const float left = look::kStartLeft + g.x;
        g_groups.push_back({gi, {left, top, left + g.width, top + float(rows) * 160 - kTileGap}, group});
    }
    std::erase_if(g_drawings, [](auto& d) { return !std::exchange(d.second.used, false); });   // of tiles that are gone or have changed
    const float content = look::kStartLeft + GridWidth(placed) + look::kStartLeft;
    TilesScroller().SetEnd(content - g_mon.w);
    TilesScroller().Carry(g_scroll, scale);
    BuildZoom(g_picture);
}

void EnterView() {
    ui::Animate(StartBackground(), L"Opacity", 0, 1, 0, motion::kStartBackgroundMs, true);
    ui::Animate(g_header, L"Opacity", 0, 1, motion::kStartTitleDelayMs, motion::kStartTitleFadeMs, true);
    for (size_t i = 0; i < g_groups.size(); ++i) {
        const wuc::ContainerVisual& g = g_groups[i].visual;
        const int delay = motion::kStartEnterDelayMs + int(i) * motion::kStartEnterStaggerMs;
        g.CenterPoint({g.Size().x / 2, g.Size().y / 2, 0});
        const float x = g.Offset().x;
        ui::Animate(g, L"Offset.X", x + motion::kStartEnterDip, x, delay, motion::kStartEnterSlideMs);
        ui::Animate(g, L"Scale.X", motion::kStartEnterScale, 1, delay, motion::kStartEnterScaleMs);
        ui::Animate(g, L"Scale.Y", motion::kStartEnterScale, 1, delay, motion::kStartEnterScaleMs);
        ui::Animate(g, L"Opacity", 0, 1, delay, motion::kStartEnterFadeMs, true);
    }
}

int TileAt(D2D1_POINT_2F p) {
    const float x = p.x + ScrollPosition();
    for (size_t i = 0; i < g_tiles.size(); ++i) {
        const D2D1_RECT_F& r = g_tiles[i].rect;
        if (x >= r.left && x < r.right && p.y >= r.top && p.y < r.bottom) return int(i);
    }
    return -1;
}

int SameTile(const std::vector<TileView>& from, int i, const std::vector<TileView>& to) {
    if (i < 0) return -1;
    const auto same = [&app = from[size_t(i)].app](const TileView& t) { return t.app == app; };
    auto before = std::count_if(from.begin(), from.begin() + i, same);   // how many of the app's come before it
    for (size_t j = 0; j < to.size(); ++j)
        if (same(to[j]) && before-- == 0) return int(j);
    return -1;
}

int ButtonAt(D2D1_POINT_2F p) {
    for (size_t i = 0; i < g_buttons.size(); ++i) {
        if (g_buttons[i].where == Button::Tiles && (ZoomedOut() || OnAppsPage() || PageMoving())) continue;
        if (g_buttons[i].where == Button::Apps && (LettersShown() || !OnAppsPage() || PageMoving())) continue;
        const D2D1_RECT_F& r = g_buttons[i].rect;
        if (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom) return int(i);
    }
    return -1;
}

void ExitTiles() {
    g_stage.CenterPoint({g_mon.w / 2, g_mon.h / 2, 0});
    ui::Animate(g_stage, L"Opacity", 1, 0, 0, motion::kStartExitTilesMs, true);
    ui::Animate(g_stage, L"Scale.X", 1, motion::kStartExitScale, 0, motion::kStartExitTilesMs);
    ui::Animate(g_stage, L"Scale.Y", 1, motion::kStartExitScale, 0, motion::kStartExitTilesMs);
    ui::Animate(g_header, L"Opacity", 1, 0, 0, motion::kStartExitTitleMs, true);
}

StartLayout& Layout() { return g_layout; }
ui::Layer* StartLayer() { return g_layer.get(); }
HMONITOR StartMonitor() { return g_monitor; }
void SetStartMonitor(HMONITOR monitor) { g_monitor = monitor; }
const ui::Monitor& StartMon() { return g_mon; }
const std::shared_ptr<const std::vector<App>>& DrawnApps() { return g_drawn; }
wuc::ContainerVisual PageVisual() { return g_page; }
wuc::ContainerVisual TilesVisual() { return g_scroll; }
const std::vector<TileView>& TileViews() { return g_tiles; }
const std::vector<GroupView>& GroupViews() { return g_groups; }
const std::vector<Button>& Buttons() { return g_buttons; }

Scroller& TilesScroller() {
    static Scroller scroller;
    return scroller;
}
float ScrollPosition() { return TilesScroller().Position(); }
float ScrollEnd() { return TilesScroller().End(); }
ULONGLONG ScrolledAt() { return TilesScroller().MovedMs(); }
void ScrollHome() { TilesScroller().ScrollHome(); }
void ScrollTo(float position) { TilesScroller().ScrollTo(position); }
void ScrollStep(float dip) { TilesScroller().ScrollStep(dip); }
void ScrollSteadily(float velocity) { TilesScroller().ScrollSteadily(velocity); }
void ScrollGlide(float position) { TilesScroller().ScrollGlide(position, motion::kZoomMs); }
void ScrollBy(float velocity) { TilesScroller().ScrollBy(velocity); }
