#include "apps_view.h"
#include <algorithm>
#include <chrono>
#include <ctime>
#include <map>
#include <memory>
#include <utility>
#include "app.h"
#include "app_order.h"
#include "apps.h"
#include "apps_page.h"
#include "look.h"
#include "motion.h"
#include "new_apps.h"
#include "start_view.h"
#include "tile_color.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

struct RowLook {   // all that the drawing of a row, a heading or a letter shows
    enum Kind { Row, Heading, Letter } kind = Row;
    float w = look::kAppWidth;
    std::wstring text;
    uint32_t color = 0;                   // the app's own, or the accent
    uint32_t newColor = 0;                // "NEW"'s; 0: it isn't
    std::shared_ptr<const Pixels> icon;   // null until loaded. Held, so another icon never gets its address
    bool operator==(const RowLook&) const = default;
};
struct Piece {     // a letter, a row or a heading, in this order and that of their places
    int index = -1;                       // in g_letters or g_rows; a heading: -1
    D2D1_RECT_F rect{};
    RowLook look;
    ui::Drawing drawing;                  // of `look`
    wuc::SpriteVisual visual{nullptr};    // maybe still an older look's
    bool built = false;                   // since the last plan
};
std::vector<Piece> g_pieces;
std::vector<AppRow> g_rows;
std::vector<AppLetter> g_letters;
float g_scale = 0;                        // the last plan's
bool g_drawn = false;                     // something was really drawn since the last plan

wuc::ContainerVisual Rows() {   // they scroll inside AppsVisual()
    static const wuc::ContainerVisual rows = ui::Compositor().CreateContainerVisual();
    return rows;
}
wuc::ContainerVisual Letters() {
    static const wuc::ContainerVisual letters = ui::Compositor().CreateContainerVisual();
    return letters;
}

int LocalDay(int64_t unixTime) {   // days since 1970, local time; 0: unknown
    tm local{};
    return unixTime && !_localtime64_s(&local, &unixTime) ? int(_mkgmtime64(&local) / 86400) : 0;
}

void Draw(Piece& p) {
    const float w = p.look.w, h = p.look.kind == RowLook::Letter ? look::kLetter : look::kAppRow, scale = g_scale;
    const wuc::SpriteVisual drawn = ui::Sprite(w, h, scale, [&look = p.look, w, h, scale](ID2D1DeviceContext* dc) {   // shows nothing that isn't in `look`
        if (look.kind == RowLook::Letter) {
            dc->Clear(D2D1::ColorF(look.color & 0xFFFFFF));   // all of it, as a tile's
            const float room = w - 2 * look::kLetterPad, wide = ui::TextWidth(look.text, look::kLetterText, DWRITE_FONT_WEIGHT_SEMI_LIGHT);
            ui::Text(dc, look.text, wide > room ? look::kLetterText * room / wide : look::kLetterText, DWRITE_FONT_WEIGHT_SEMI_LIGHT,
                     {look::kLetterPad, 0, w, h - look::kLetterPad / 2}, look::kText, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_FAR);
            return;
        }
        if (look.kind == RowLook::Heading) {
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
    (p.look.kind == RowLook::Letter ? Letters() : Rows()).Children().InsertAtTop(p.visual);
    if (p.look.kind == RowLook::Letter) g_letters[size_t(p.index)].visual = p.visual;
    if (p.look.kind == RowLook::Row) g_rows[size_t(p.index)].visual = p.visual;
}

Piece* NextPiece(bool missingOnly) {   // on the screen first; null: all are built
    const float left = AppsScroller().Position();
    Piece* next = nullptr;
    for (Piece& p : g_pieces) {
        if (p.built || (missingOnly && p.visual)) continue;
        const bool letter = p.look.kind == RowLook::Letter;
        if (letter == LettersShown() && (letter || (p.rect.right > left && p.rect.left < left + StartMon().w))) return &p;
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

const std::vector<AppLetter>& AppLetters() { return g_letters; }

int LetterAt(D2D1_POINT_2F p) {
    for (size_t i = 0; i < g_letters.size(); ++i) {
        const D2D1_RECT_F& r = g_letters[i].rect;
        if (p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom) return g_letters[i].visual ? int(i) : -1;
    }
    return -1;
}

Scroller& AppsScroller() {
    static Scroller scroller;
    return scroller;
}

wuc::ContainerVisual AppsVisual() {
    static const wuc::ContainerVisual page = [] {
        const wuc::ContainerVisual v = ui::Compositor().CreateContainerVisual(), rows = ui::Compositor().CreateContainerVisual();
        rows.Children().InsertAtTop(Rows());   // one inside the other: `rows` shrinks around the screen's middle, wherever Rows() is
        v.Children().InsertAtTop(rows);
        v.Children().InsertAtTop(Letters());
        GoWithLetters(rows, false, motion::kRowsAway);
        GoWithLetters(Letters(), true, motion::kLettersAway);
        return v;
    }();
    return page;
}

wuc::ContainerVisual AppRowsVisual() { return Rows(); }

wuc::SpriteVisual AppPlate(const App& app, float scale) {
    constexpr float size = look::kAppPlate, gap = (size - look::kIconSmall) / 2;
    return ui::Sprite(size, size, (scale ? scale : StartMon().scale) * look::kPlateSharp, [&app](ID2D1DeviceContext* dc) {
        dc->Clear(D2D1::ColorF((app.tileColor ? app.tileColor : CurrentSettings().startAccent) & 0xFFFFFF));   // all of it, as a tile's
        if (app.icon) ui::Bitmap(dc, *app.icon, {gap, gap, size - gap, size - gap});
    });
}

void PlanApps() {
    const ui::Monitor& mon = StartMon();
    const Settings& s = CurrentSettings();
    const auto apps = Apps();
    if (mon.scale != g_scale) {   // no drawing fits: we let go of all (g_rows, g_letters below) before BuildApps, a timer later, draws anew
        g_pieces.clear();
        Rows().Children().RemoveAll();
        Letters().Children().RemoveAll();
        AppsScroller().Carry(Rows(), mon.scale);
    }
    g_scale = mon.scale;
    for (const wuc::ContainerVisual& v : {Rows().Parent(), Letters()}) v.CenterPoint({mon.w / 2, mon.h / 2, 0});   // as the letters come and go

    std::multimap<std::pair<RowLook::Kind, std::wstring>, Piece> old;   // letters and headings by their title, rows by their app
    for (Piece& p : g_pieces) {
        std::wstring key = p.look.kind == RowLook::Row ? g_rows[size_t(p.index)].app : p.look.text;
        old.emplace(std::pair(p.look.kind, std::move(key)), std::move(p));
    }
    g_pieces.clear();
    g_rows.clear();
    g_letters.clear();
    const auto place = [&](const std::wstring& key, D2D1_POINT_2F at, RowLook look) {
        Piece p;
        if (const auto was = old.find({look.kind, key}); was != old.end()) {
            p = std::move(was->second);
            old.erase(was);
        }
        if (p.look != look) p.drawing = {};
        p.look = std::move(look);
        p.built = false;
        const RowLook::Kind kind = p.look.kind;
        p.index = kind == RowLook::Row ? int(g_rows.size()) : kind == RowLook::Letter ? int(g_letters.size()) : -1;
        const float x = ui::Snap(at.x, mon.scale), y = ui::Snap(at.y, mon.scale);   // whole pixels: sharp text
        p.rect = {x, y, x + p.look.w, y + (kind == RowLook::Letter ? look::kLetter : look::kAppRow)};
        if (p.visual) {
            p.visual.Offset({x, y, 0});
            p.visual.IsVisible(true);   // hidden as its app was opened
        }
        if (kind == RowLook::Row) {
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
    // The letters first, so BuildApps draws them right after what the screen shows.
    const float square = s.appsByDate ? look::kLetterDate : look::kLetter, gap = look::kLetterGap;
    const int down = LetterRows(int(sections.size()), square, mon.w, mon.h);
    for (int i = 0; i < int(sections.size()); ++i) {
        const std::wstring& title = sections[size_t(i)].title;
        place(title, {look::kStartLeft + float(i / down) * (square + gap), look::kStartTop + float(i % down) * (look::kLetter + gap)},
              {.kind = RowLook::Letter, .w = square, .text = title, .color = s.startAccent});
        g_letters.push_back({g_pieces.back().rect, float(places.headings[size_t(i)].column) * look::kAppColumn, g_pieces.back().visual});
    }
    const auto cell = [](AppCell c) {
        return D2D1_POINT_2F{look::kStartLeft + float(c.column) * look::kAppColumn, look::kStartTop + float(c.row) * look::kAppRow};
    };
    for (size_t i = 0; i < sections.size(); ++i) {
        place(sections[i].title, cell(places.headings[i]), {.kind = RowLook::Heading, .text = sections[i].title});
        for (size_t j = 0; j < sections[i].apps.size(); ++j) {
            const App& a = (*apps)[sections[i].apps[j]];
            place(a.id, cell(places.apps[i][j]), {.text = a.name, .color = a.tileColor ? a.tileColor : s.startAccent,
                                                  .newColor = IsNewApp(a.id) ? newColor : 0, .icon = a.icon});
        }
    }
    for (const auto& [key, gone] : old)
        if (gone.visual) gone.visual.Parent().Children().Remove(gone.visual);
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

bool AppsMissing() { return NextPiece(true) != nullptr; }
