#include "live_tiles.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <string>
#include <utility>
#include "apps.h"
#include "apps_page.h"
#include "edges.h"
#include "look.h"
#include "motion.h"
#include "notifications.h"
#include "start.h"
#include "start_zoom.h"
#include "tile_color.h"
#include "tile_turns.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr UINT kBeatMs = 1000;
constexpr double kStepMs = 2;    // a step begins no tile after this long, as in apps_page.cpp
constexpr UINT kLiftMs = 100;    // how often a step that waits for a finger to go looks
constexpr ULONGLONG kFrames = 100;   // so much longer than kPeekMs, and a slide is surely over

struct Layers {   // what lies on a tile that has notifications. They are its visual's, so a build throws them away with that
    wuc::CompositionBrush plain{nullptr};   // the tile's own picture. Meanwhile it has only its colour, unless it is small
    wuc::SpriteVisual label{nullptr};       // name and number; null: the tile is as any other
    wuc::ContainerVisual strip{nullptr};    // the faces, each a tile's height below the last; null on a small tile
    std::vector<wuc::SpriteVisual> faces;   // the last one is the one that is seen, or on its way there
    float up = 0;                           // how far up the strip is, or is on its way to
    ULONGLONG slides = 0;                   // until then (GetTickCount64); 0: it rests, with one face
};

struct LiveTile {
    std::vector<Note> notes;   // its app's, newest first
    TileTurns turns;
    bool begun = false;        // it has its moment
    std::vector<Note> shown;   // on its face; none: the icon
    std::wstring number;
    TileLook look;             // what the two below were drawn for. Kept for the next build
    ui::Drawing face, label;
    Layers on;
    bool redo = false, turn = false;   // waits for Step: its number has changed; it moves on
};
std::vector<LiveTile> g_live;   // by TileViews()'s index
std::vector<Note> g_notes;      // all there are, newest first
bool g_seen = false;            // Start is open
int64_t g_since = 0;            // since when (Unix time)
unsigned g_beat = 0;
size_t g_begun = 0;             // how many tiles have begun their turns
UINT_PTR g_beatTimer = 0, g_stepTimer = 0;

bool EffectsOn() {   // Windows' "Animation effects"
    BOOL on = TRUE;
    return !SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0) || on;
}

// A finger on any window of any program's, or a button held down on Start: then nothing is drawn, and no tile moves on. Most
// drawings take under 2 ms, but now and then Windows takes over 10, to make room for one.
bool Held() { return StartPressed() || TouchedLately(); }

// These are on its face now. The one way to change that: a kept drawing always shows what `shown` says. False: they were already.
bool Show(LiveTile& l, std::vector<Note> notes) {
    if (notes == l.shown) return false;
    l.shown = std::move(notes);
    l.face = {};
    return true;
}

bool Small(const LiveTile& l) { return l.look.size == TileSize::Small; }

void DrawFace(ID2D1DeviceContext* dc, const LiveTile& l) {
    if (l.shown.empty()) return DrawTileIcon(dc, l.look);
    const bool large = l.look.size == TileSize::Large;
    const uint32_t color = TileTextColor(l.look.color);
    const float right = l.look.w - look::kNoteRight, lines = float(large ? look::kNoteLinesLarge : look::kNoteLines);
    float top = large ? look::kNoteTopLarge : look::kNoteTop;
    for (const Note& n : l.shown) {
        const float text = top + look::kNoteHeaderLine;
        ui::Lines(dc, n.header, look::kNoteHeader, DWRITE_FONT_WEIGHT_LIGHT, look::kNoteHeaderLine, {look::kNoteLeft, top, right, text}, color);
        ui::Lines(dc, n.text, look::kTileName, DWRITE_FONT_WEIGHT_SEMI_LIGHT, look::kNoteLine,
                  {look::kNoteLeft, text, right, text + lines * look::kNoteLine}, color);
        top += look::kNoteStep;
    }
}

void DrawLabel(ID2D1DeviceContext* dc, const LiveTile& l) {
    const uint32_t color = TileTextColor(l.look.color);
    const float w = l.look.w, h = l.look.h;
    const auto number = [&](float size, D2D1_RECT_F box) {
        ui::Text(dc, l.number, size, DWRITE_FONT_WEIGHT_SEMI_BOLD, box, color, DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    };
    if (Small(l)) {
        const float bottom = h - look::kNumberSmallBottom;
        return number(look::kNumberSmall, {0, bottom - look::kNumberSmallHeight, w - look::kNumberSmallRight, bottom});
    }
    float right = w - look::kTilePad;
    if (!l.number.empty()) {
        number(look::kNumber, {0, h - look::kTileNameHeight, w - look::kNumberRight, h - 4});
        right = w - look::kNumberRight - ui::TextWidth(l.number, look::kNumber, DWRITE_FONT_WEIGHT_SEMI_BOLD) - look::kNumberGap;
    }
    DrawTileName(dc, l.look, right);
}

wuc::SpriteVisual Draw(const LiveTile& l, void (*draw)(ID2D1DeviceContext*, const LiveTile&), ui::Drawing& kept) {
    return ui::Sprite(l.look.w, l.look.h, l.look.scale, [&](ID2D1DeviceContext* dc) { draw(dc, l); }, &kept);
}

void Undress(size_t i) {   // back to the tile's own picture
    LiveTile& l = g_live[i];
    if (!l.on.label) return;
    const wuc::SpriteVisual tile = TileViews()[i].visual;
    tile.Brush(l.on.plain);
    tile.Children().Remove(l.on.label);
    if (l.on.strip) tile.Children().Remove(l.on.strip.Parent());
    l.on = {};
    l.face = l.label = {};
}

// Puts its number on the tile, and the first time also the face it has.
void Dress(size_t i) {
    LiveTile& l = g_live[i];
    if (l.notes.empty() && l.shown.empty() && !l.on.slides) return Undress(i);
    const size_t n = l.notes.size();
    const std::wstring number = n > 99 ? L"99+" : n ? std::to_wstring(n) : L"";
    if (number != l.number) l.label = {};
    l.number = number;
    const wuc::SpriteVisual label = Draw(l, DrawLabel, l.label);
    if (l.on.label) return l.on.label.Brush(label.Brush());
    const wuc::SpriteVisual tile = TileViews()[i].visual;
    l.on.plain = tile.Brush();
    l.on.label = label;
    if (!Small(l)) {
        const wuc::Compositor c = ui::Compositor();
        tile.Brush(c.CreateColorBrush(ui::ColorOf(0xFF000000 | l.look.color)));
        const wuc::ContainerVisual window = c.CreateContainerVisual();
        window.Size(tile.Size());
        window.Clip(c.CreateInsetClip());
        l.on.strip = c.CreateContainerVisual();
        l.on.faces.push_back(Draw(l, DrawFace, l.face));
        l.on.strip.Children().InsertAtTop(l.on.faces.back());
        window.Children().InsertAtTop(l.on.strip);
        tile.Children().InsertAtTop(window);
    }
    tile.Children().InsertAtTop(label);
}

void KeepFaces(Layers& on, size_t last) {   // the others go, with their pictures
    for (; on.faces.size() > last; on.faces.erase(on.faces.begin())) on.strip.Children().Remove(on.faces.front());
}

void Rest(size_t i) {   // the last face is where it belongs
    Layers& on = g_live[i].on;
    KeepFaces(on, 1);
    on.strip.StopAnimation(L"Offset.Y");
    on.strip.Offset({0, 0, 0});
    on.faces.back().Offset({0, 0, 0});
    on.up = 0;
    on.slides = 0;
    if (g_live[i].notes.empty() && g_live[i].shown.empty()) Undress(i);
}

void TurnTile(size_t i) {
    LiveTile& l = g_live[i];
    if (!l.on.strip || ZoomedOut() || OnAppsPage()) return;   // there it stays as it is; what is new is still its next face
    const bool moves = EffectsOn();
    moves ? l.turns.Next(l.notes.size(), g_beat) : l.turns.Newest(l.notes.size());
    if (!Show(l, OnFace(l.notes, l.turns.turns))) return;
    KeepFaces(l.on, 2);   // in the middle of a slide those two are seen. An app that sends one after the other never lets it rest
    const wuc::SpriteVisual face = Draw(l, DrawFace, l.face);
    l.on.faces.push_back(face);
    l.on.strip.Children().InsertAtTop(face);
    if (!moves) return Rest(i);
    l.on.up += face.Size().y;
    face.Offset({0, l.on.up, 0});
    ui::Move(l.on.strip, L"Offset.Y", -l.on.up, motion::kPeekMs);   // from where it is, also in the middle of a slide
    l.on.slides = GetTickCount64() + motion::kPeekMs + kFrames;
}

void CALLBACK OnBeat(HWND, UINT, UINT_PTR, DWORD);
void CALLBACK OnStep(HWND, UINT, UINT_PTR, DWORD);

void Stop(UINT_PTR& timer) {
    if (timer) KillTimer(nullptr, std::exchange(timer, 0));
}

void KeepBeat() {   // only while a tile takes turns
    if (!g_seen || std::ranges::none_of(g_live, [](const LiveTile& l) { return l.on.strip != nullptr; })) Stop(g_beatTimer);
    else if (!g_beatTimer) g_beatTimer = SetTimer(nullptr, 0, kBeatMs, OnBeat);
}

void Step() {   // what waits, for about kStepMs; the rest soon, or once the finger has gone
    const bool held = Held();
    const auto start = std::chrono::steady_clock::now();
    for (size_t i = 0; i < g_live.size(); ++i) {
        LiveTile& l = g_live[i];
        if (!l.redo && !l.turn) continue;
        if (held || std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() > kStepMs) {
            g_stepTimer = SetTimer(nullptr, g_stepTimer, held ? kLiftMs : USER_TIMER_MINIMUM, OnStep);
            return;
        }
        if (std::exchange(l.redo, false)) Dress(i);
        if (std::exchange(l.turn, false)) TurnTile(i);
    }
    Stop(g_stepTimer);
    KeepBeat();
}

void CALLBACK OnStep(HWND, UINT, UINT_PTR, DWORD) { Step(); }

void CALLBACK OnBeat(HWND, UINT, UINT_PTR, DWORD) {
    ++g_beat;
    const bool held = Held();
    for (size_t i = 0; i < g_live.size(); ++i) {
        LiveTile& l = g_live[i];
        if (l.on.slides && GetTickCount64() >= l.on.slides) Rest(i);
        if (l.on.strip && l.turns.Due(g_beat) && !held) l.turn = true;
    }
    Step();
}

void Deal(int64_t since) {   // g_notes to their tiles. What came after `since` is a face at once
    const auto apps = DrawnApps();
    std::vector<TileName> names;
    for (const TileView& t : TileViews()) {
        const App* app = Layout().groups[t.ref.group].tiles[t.ref.tile].liveOff ? nullptr : FindApp(*apps, t.app);
        names.push_back(app ? TileName{t.app, app->name} : TileName{});   // the Desktop tile is no app
    }
    std::vector<std::vector<Note>> notes = NotesByTile(g_notes, names);
    const bool effects = EffectsOn();
    for (size_t i = 0; i < g_live.size(); ++i) {
        LiveTile& l = g_live[i];
        if (!l.begun && !Small(l) && !notes[i].empty()) {
            l.begun = true;
            l.turns.moment = FirstMoment(g_begun++);
        }
        if (notes[i] == l.notes) continue;
        const News news = WhatIsNew(l.notes, notes[i], since);
        l.notes = std::move(notes[i]);
        if (l.turns.Changed(l.notes.size(), news) || !effects) l.turn = true;
        l.redo = true;
    }
}
}   // namespace

void OnNotes() {
    g_notes = NotesNow();   // asked for each time, or no other message comes
    if (!g_seen) return;    // the next build deals them
    Deal(g_since);
    Step();
}

void SeeLiveTiles(HWND app, bool seen) {
    g_seen = seen;
    if (seen) g_since = std::time(nullptr);
    else Stop(g_stepTimer);
    KeepBeat();
    WatchNotes(app, seen);
}

void BuildLiveTiles(const std::vector<TileView>& before) {
    std::vector<LiveTile> old = std::exchange(g_live, std::vector<LiveTile>(TileViews().size()));
    for (size_t i = 0; i < old.size(); ++i)
        if (const int now = old[i].notes.empty() ? -1 : SameTile(before, int(i), TileViews()); now >= 0) g_live[size_t(now)] = std::move(old[i]);
    for (size_t i = 0; i < g_live.size(); ++i) {
        LiveTile& l = g_live[i];
        l.on = {};   // the old view's
        const int each = TileViews()[i].look.size == TileSize::Large ? look::kNotesLarge : 1;
        if (l.turns.turns.each != each) {
            l.turns.Resize(each);
            Show(l, OnFace(l.notes, l.turns.turns));
        }
        if (l.look != TileViews()[i].look) l.face = l.label = {};
        l.look = TileViews()[i].look;
    }
    Deal(INT64_MAX);   // a tile that is new here has nothing new to tell
    const bool effects = EffectsOn();
    for (size_t i = 0; i < g_live.size(); ++i) {
        LiveTile& l = g_live[i];
        l.redo = l.turn = false;
        if (Small(l) || l.notes.empty()) {   // small, or its notifications have gone, or were switched off
            l.turns.turns.face = 0;
            Show(l, {});
        } else if (!effects) {
            l.turns.Newest(l.notes.size());
            Show(l, OnFace(l.notes, l.turns.turns));
        }
        if (!l.notes.empty()) Dress(i);
    }
    KeepBeat();
}

const std::vector<Note>& TileNotes(int tile) { return g_live[size_t(tile)].notes; }

ui::wuc::SpriteVisual FlatTile(int tile) {
    const LiveTile& l = g_live[size_t(tile)];
    if (!l.on.label) return TileViews()[size_t(tile)].visual;
    return ui::Sprite(l.look.w, l.look.h, l.look.scale, [&l](ID2D1DeviceContext* dc) {
        DrawTileColor(dc, l.look);
        DrawFace(dc, l);
        DrawLabel(dc, l);
    });
}
