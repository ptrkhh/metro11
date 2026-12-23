#include "apps_view.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <map>
#include <memory>
#include <utility>
#include "app.h"
#include "app_order.h"
#include "apps.h"
#include "look.h"
#include "new_apps.h"
#include "start_view.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

struct RowLook {   // all that a row's or a heading's drawing shows
    bool heading = false;
    std::wstring text;
    uint32_t color = 0;                   // the app's own, or the accent
    uint32_t newColor = 0;                // "NEW"'s; 0: it isn't
    std::shared_ptr<const Pixels> icon;   // null until loaded. Held, so another icon never gets its address
    bool operator==(const RowLook&) const = default;
};
struct Piece {     // a row or a heading, in the order of their places
    int row = -1;                         // in g_rows; -1: a heading
    D2D1_RECT_F rect{};
    RowLook look;
    ui::Drawing drawing;                  // of `look`
    wuc::SpriteVisual visual{nullptr};    // maybe still an older look's
    bool built = false;                   // since the last plan
};
std::vector<Piece> g_pieces;
std::vector<AppRow> g_rows;
float g_scale = 0;                        // the last plan's
bool g_drawn = false;                     // something was really drawn since the last plan

wuc::ContainerVisual Rows() {   // they scroll inside AppsVisual()
    static const wuc::ContainerVisual rows = ui::Compositor().CreateContainerVisual();
    return rows;
}

int LocalDay(int64_t unixTime) {   // days since 1970, local time; 0: unknown
    tm local{};
    return unixTime && !_localtime64_s(&local, &unixTime) ? int(_mkgmtime64(&local) / 86400) : 0;
}

double Luminance(uint32_t rgb) {
    const auto part = [rgb](int shift) {
        const double c = (rgb >> shift & 0xFF) / 255.0;
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * part(16) + 0.7152 * part(8) + 0.0722 * part(0);
}

// `color` made lighter until it can be read on `background` (a contrast of 4.5), or white.
uint32_t LightEnough(uint32_t color, uint32_t background) {
    const double least = 4.5 * (Luminance(background) + 0.05) - 0.05;
    for (int white = 0; white < 100; white += 5) {
        uint32_t mixed = 0xFF;
        for (const int shift : {16, 8, 0}) {
            const uint32_t c = color >> shift & 0xFF;
            mixed = mixed << 8 | (c + (0xFF - c) * uint32_t(white) / 100);
        }
        if (Luminance(mixed) >= least) return mixed;
    }
    return 0xFFFFFFFF;
}

void Draw(Piece& p) {
    const float w = look::kAppWidth, h = look::kAppRow, scale = g_scale;
    const wuc::SpriteVisual drawn = ui::Sprite(w, h, scale, [&look = p.look, w, h, scale](ID2D1DeviceContext* dc) {   // shows nothing that isn't in `look`
        if (look.heading) {
            ui::Text(dc, look.text, look::kGroupName, DWRITE_FONT_WEIGHT_SEMI_LIGHT, {0, 0, w, h}, look::kText,
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            return;
        }
        const float top = (h - look::kAppPlate) / 2, icon = (look::kAppPlate - look::kIconSmall) / 2;
        ui::FillRect(dc, {0, ui::Snap(top, scale), ui::Snap(look::kAppPlate, scale), ui::Snap(h - top, scale)}, 0xFF000000 | look.color);
        if (look.icon) ui::Bitmap(dc, *look.icon, {icon, top + icon, icon + look::kIconSmall, top + icon + look::kIconSmall});
        ui::Text(dc, look.text, look::kAppName, DWRITE_FONT_WEIGHT_SEMI_LIGHT,
                 {look::kAppText, 0, w, look.newColor ? look::kAppNewTop : h}, look::kText, DWRITE_TEXT_ALIGNMENT_LEADING,
                 look.newColor ? DWRITE_PARAGRAPH_ALIGNMENT_FAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if (look.newColor)
            ui::Text(dc, L"NEW", look::kAppNew, DWRITE_FONT_WEIGHT_SEMI_BOLD, {look::kAppText, look::kAppNewTop, w, h}, look.newColor);
    }, &p.drawing);
    p.built = true;
    if (p.visual) {   // in its place already
        p.visual.Brush(drawn.Brush());
        return;
    }
    p.visual = drawn;
    p.visual.Offset({p.rect.left, p.rect.top, 0});
    Rows().Children().InsertAtTop(p.visual);
    if (p.row >= 0) g_rows[size_t(p.row)].visual = p.visual;
}

Piece* NextPiece(bool missingOnly) {   // on the screen first; null: all are built
    const float left = AppsScroller().Position();
    Piece* next = nullptr;
    for (Piece& p : g_pieces) {
        if (p.built || (missingOnly && p.visual)) continue;
        if (p.rect.right > left && p.rect.left < left + StartMon().w) return &p;
        if (!next && !missingOnly) next = &p;
    }
    return next;
}
}   // namespace

const std::vector<AppRow>& AppRowViews() { return g_rows; }

int AppRowAt(D2D1_POINT_2F p) {
    const float x = p.x + AppsScroller().Position();
    for (size_t i = 0; i < g_rows.size(); ++i) {
        const D2D1_RECT_F& r = g_rows[i].rect;
        if (x >= r.left && x < r.right && p.y >= r.top && p.y < r.bottom) return g_rows[i].visual ? int(i) : -1;
    }
    return -1;
}

Scroller& AppsScroller() {
    static Scroller scroller;
    return scroller;
}

wuc::ContainerVisual AppsVisual() {
    static const wuc::ContainerVisual page = [] {
        const wuc::ContainerVisual v = ui::Compositor().CreateContainerVisual();
        v.Children().InsertAtTop(Rows());
        return v;
    }();
    return page;
}

void PlanApps() {
    const ui::Monitor& mon = StartMon();
    const Settings& s = CurrentSettings();
    const auto apps = Apps();
    if (mon.scale != g_scale) {   // no drawing fits: gone before the new ones are made, so there are never two full sets
        g_pieces.clear();
        Rows().Children().RemoveAll();
        AppsScroller().Carry(Rows(), mon.scale);
    }
    g_scale = mon.scale;

    std::multimap<std::pair<bool, std::wstring>, Piece> old;   // headings by their title, rows by their app
    for (Piece& p : g_pieces) {
        std::wstring key = p.row < 0 ? p.look.text : g_rows[size_t(p.row)].app;
        old.emplace(std::pair(p.row < 0, std::move(key)), std::move(p));
    }
    g_pieces.clear();
    g_rows.clear();
    const auto place = [&](const std::wstring& key, AppCell cell, RowLook look) {
        Piece p;
        if (const auto was = old.find({look.heading, key}); was != old.end()) {
            p = std::move(was->second);
            old.erase(was);
        }
        if (p.look != look) p.drawing = {};
        p.look = std::move(look);
        p.built = false;
        p.row = p.look.heading ? -1 : int(g_rows.size());
        const float x = ui::Snap(look::kStartLeft + float(cell.column) * look::kAppColumn, mon.scale);   // whole pixels: sharp text
        const float y = ui::Snap(look::kStartTop + float(cell.row) * look::kAppRow, mon.scale);
        p.rect = {x, y, x + look::kAppWidth, y + look::kAppRow};
        if (p.visual) p.visual.Offset({x, y, 0});
        if (!p.look.heading) {
            const float top = y + (look::kAppRow - look::kAppPlate) / 2;
            g_rows.push_back({key, p.rect, {x, top, x + look::kAppPlate, top + look::kAppPlate}, p.visual});
        }
        g_pieces.push_back(std::move(p));
    };

    std::vector<AppEntry> entries;
    for (const App& a : *apps) entries.push_back({a.name, LocalDay(a.installed)});
    const std::vector<AppSection> sections = SortApps(entries, s.appsByDate ? AppSort::Date : AppSort::Name, LocalDay(time(nullptr)));
    std::vector<size_t> counts;
    for (const AppSection& section : sections) counts.push_back(section.apps.size());
    const AppPlaces places = PlaceApps(counts, AppRows(mon.h));
    const uint32_t newColor = LightEnough(s.startAccent, s.startBackground);
    for (size_t i = 0; i < sections.size(); ++i) {
        place(sections[i].title, places.headings[i], {.heading = true, .text = sections[i].title});
        for (size_t j = 0; j < sections[i].apps.size(); ++j) {
            const App& a = (*apps)[sections[i].apps[j]];
            place(a.id, places.apps[i][j], {.text = a.name, .color = a.tileColor ? a.tileColor : s.startAccent,
                                            .newColor = IsNewApp(a.id) ? newColor : 0, .icon = a.icon});
        }
    }
    for (const auto& [key, gone] : old)
        if (gone.visual) Rows().Children().Remove(gone.visual);
    const float end = std::max(0.0f, 2 * look::kStartLeft + float(places.columns) * look::kAppColumn -
                                         (look::kAppColumn - look::kAppWidth) - mon.w);
    if (end != AppsScroller().End()) {   // else a scroll that still coasts goes on
        AppsScroller().SetEnd(end);
        AppsScroller().ScrollStep(0);   // it stays where it is, within the new end
    }
    g_drawn = false;
}

bool BuildApps(double ms, bool missingOnly) {
    const auto start = std::chrono::steady_clock::now();
    while (Piece* p = NextPiece(missingOnly)) {
        if (!std::exchange(g_drawn, true)) p->drawing = {};   // drawn anew: only that notices a lost graphics device (ui.h)
        Draw(*p);
        if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() >= ms) break;
    }
    return NextPiece(false) != nullptr;
}
