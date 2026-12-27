#pragma once
#include <windows.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "apps.h"
#include "scroller.h"
#include "start_layout.h"
#include "ui.h"

// What Start shows. UI thread only. DIPs are Start's, from the monitor's top-left.
struct TileLook {   // all that a tile's picture shows; a live one's changes on top of it (live_tiles.h)
    TileSize size = TileSize::Medium;
    float w = 0, h = 0, scale = 1;
    uint32_t color = 0;                   // the app's own, or the accent
    bool desktop = false;                 // our own tile: a glyph instead of an icon
    std::wstring name;                    // empty on a small tile
    std::shared_ptr<const Pixels> icon;   // null until loaded. Held, so another icon never gets its address
    auto operator<=>(const TileLook&) const = default;
};
// Its parts, for a DrawFn of its size.
void DrawTileColor(ID2D1DeviceContext* dc, const TileLook& look);
void DrawTileIcon(ID2D1DeviceContext* dc, const TileLook& look);
void DrawTileName(ID2D1DeviceContext* dc, const TileLook& look, float right);   // as far as `right`

struct TileView {
    TileRef ref;                    // its place in the layout (hidden tiles have no TileView)
    std::wstring app;               // the Apps folder ID, or kDesktopTile
    D2D1_RECT_F rect;               // with the tiles scrolled to the start
    ui::wuc::SpriteVisual visual{nullptr};
    TileLook look;
};
struct GroupView {
    size_t group;                   // its index in the layout
    D2D1_RECT_F rect;               // its tiles' area
    ui::wuc::ContainerVisual visual{nullptr};
};
struct Button {   // something at the top right, the "-" or an arrow: not scrolled, pressed like a tile
    enum Where { Always, Tiles, Apps } where;   // on both pages; on Start's own, but not zoomed out; on All Apps, but not with its letters
    D2D1_RECT_F rect;
    std::function<void()> invoke;
    ui::wuc::SpriteVisual visual{nullptr};
};

StartLayout& Layout();              // start.json's tiles, hidden ones too
// Everything Start shows, for `monitor` at the current settings. The first build makes the layer, which sends its
// messages to `handler`. `zoomOut` is what the "-" buttons do, `turnPage` what the arrows do. All Apps' rows are
// apps_view.cpp's.
void BuildView(HMONITOR monitor, const ui::Layer::Handler& handler, std::function<void()> zoomOut,
               std::function<void(bool toApps)> turnPage);
ui::Layer* StartLayer();            // null before the first build
HMONITOR StartMonitor();            // the last build's; null before it
void SetStartMonitor(HMONITOR monitor);
const ui::Monitor& StartMon();      // its values at that build
const std::shared_ptr<const std::vector<App>>& DrawnApps();   // the app list the tiles were drawn from
ui::wuc::ContainerVisual PageVisual();    // everything Start shows
ui::wuc::ContainerVisual TilesVisual();   // the tiles; it scrolls
ui::wuc::SpriteVisual NameSprite(const std::wstring& name, float w);   // a group's name; one too long ends in "..."

const std::vector<TileView>& TileViews();
// Where the tile `from[i]` is in `to`, another build's TileViews(): the same app's, its second for its second. -1: gone,
// or `i` is -1. Not by `ref`: a change of the layout renumbers.
int SameTile(const std::vector<TileView>& from, int i, const std::vector<TileView>& to);
const std::vector<GroupView>& GroupViews();
const std::vector<Button>& Buttons();
int TileAt(D2D1_POINT_2F p);        // in the normal view, as it is scrolled; -1: none
int ButtonAt(D2D1_POINT_2F p);      // -1: none

Scroller& TilesScroller();          // Start's own page's; the functions below are short for it
float ScrollPosition();
float ScrollEnd();                  // the furthest it scrolls
ULONGLONG ScrolledAt();             // GetTickCount64 when the tiles last moved
void ScrollHome();                  // to the start, and ScrollPosition() says so at once
void ScrollTo(float position);      // at once
void ScrollStep(float dip);         // by that much, at once, within its ends; 0: it stops exactly where it is
void ScrollSteadily(float velocity);   // DIP/s, to the end that way
void ScrollGlide(float position);   // along with a zoom
void ScrollBy(float velocity);      // DIP/s, with inertia

void EnterView();                   // the opening's motion
void ExitTiles();                   // the closing's motion, but for the background
