#include "switcher.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "actions.h"
#include "app.h"
#include "attention.h"
#include "card.h"
#include "charms.h"
#include "corners.h"
#include "edges.h"
#include "files.h"
#include "glide.h"
#include "look.h"
#include "maximizer.h"
#include "menu.h"
#include "motion.h"
#include "pan_velocity.h"
#include "picture.h"
#include "splash.h"
#include "start.h"
#include "start_edit.h"
#include "start_tip.h"
#include "snap.h"
#include "tile_color.h"
#include "turn.h"
#include "ui.h"
#include "windows.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;
using Clock = std::chrono::steady_clock;

enum class State { Hidden, Open, Leaving, Coming };   // the last: with a finger (PeekSwitcher)
constexpr UINT_PTR kLookTimer = 1, kHoldTimer = 2;   // on the strip's window
constexpr UINT kLookMs = 250;            // how often it looks at what is open, and at the titles
constexpr double kFillMs = 3;            // new pictures and titles take so long per frame at most, and one more
constexpr double kComesMs = 167;         // with a finger that turned back close to the edge, or paused, it comes to its place so fast
constexpr float kJump = 0.4f;            // of its width, from one update to the next: that is a pause (SwipeReturn::Share), no finger
constexpr int kUnderCard = 2;            // so many frames it stays under the card of the chosen window: that shows with its first
constexpr ULONGLONG kTouchpadMs = 500;   // after a touchpad's fine step, a whole notch is the touchpad's too
constexpr int kNothing = -1, kStart = -2;   // under a pointer, instead of an entry
constexpr double kInFrontMs = 1000;      // so long at most the hint waits for the window it went to
constexpr float kLiftDip = 12;           // so far a picture is pulled before it comes out
constexpr double kLiftMs = 167;          // it grows to the card's size for so long
constexpr int kPutBackMs = 250;          // back to its place
constexpr double kMissedMs = 10;         // a mouse's release comes so long after its button is up at most: less than a frame
constexpr double kArrivesMs = 34;        // so long before that is over, about two frames, it shows in the strip again, under the card

// The pictures lie over all else in their window, and only the UI thread can move them. So the names on them, down to Start's
// row, and that row are windows of their own over it, and the UI thread moves the names and the frame too, in the same step for
// each frame.
std::unique_ptr<ui::Layer> g_layer, g_names, g_row;
wuc::ContainerVisual g_panel{nullptr}, g_namesPanel{nullptr}, g_rowPanel{nullptr};   // the content of the three; Offset.x slides them in and out
wuc::ContainerVisual g_list{nullptr}, g_namesList{nullptr};   // the frame; the names. Their Offset.y scrolls them
wuc::ContainerVisual g_frame{nullptr};   // around the picture under the pointer: Start's accent, and the strip's colour where the picture is
wuc::SpriteVisual g_background{nullptr}, g_frameColor{nullptr}, g_frameInside{nullptr}, g_light{nullptr};   // the last: over Start's button

struct Entry {
    HWND window = nullptr;
    std::wstring title;
    RECT at{};       // the picture, in pixels from the list's top left
    wuc::SpriteVisual label{nullptr};       // the title on its band. It and the picture are only there in the sight and near it
    std::unique_ptr<LivePicture> picture;   // null with a label: Windows gives none
    bool wants = false;                     // the band is marked: the app wants attention
    bool away = false;                      // dragged out: its place is empty
};
std::vector<Entry> g_entries;
HWND g_front = nullptr;     // the one that was in front as it opened: not in the list
HWND g_menuOf = nullptr;    // the one whose menu is open: it keeps its place and the frame
State g_state = State::Hidden;
bool g_active = false;      // it has the foreground (see SwitcherForeground)
bool g_told = false;        // that Windows doesn't let us close an administrator's app
HMONITOR g_monitor = nullptr;
ui::Monitor g_mon{};
float g_wide = 0;           // the strip, in DIPs that make whole pixels
float g_rowScale = 1;       // Windows' own: the button is as the corner's tip, whatever the Switcher size
LONG g_rowPx = 0;           // the row's height, which is the button's side

bool g_moving = false;      // Frame runs
float g_x = 0;              // the panels' place
float g_share = 0;          // while it comes with a finger: how much of it shows
int g_ready = 0;            // so many of Prepare's steps are done
struct Slide {
    float from = 0, to = 0;
    Clock::time_point start;
} g_slide;
int g_under = 0;            // frames left under a card
float g_scroll = 0, g_end = 0;   // DIPs; 0 to g_end
struct Run {                // the list scrolls by itself: after a finger let go, or by a notch of the wheel
    enum { None, Glide, Notch } kind = None;
    float from = 0, to = 0, velocity = 0;
    Clock::time_point start;
} g_run;
ULONGLONG g_fineMs = 0;     // when the last fine step came
double g_stepMs = 0;        // the longest Frame, for the log

struct Press {              // the one pointer down on it
    bool down = false;
    UINT32 id = 0;
    D2D1_POINT_2F at{};     // where it went down, or began to pan
    float scroll = 0;       // g_scroll then
    int on = kNothing;      // what a release would choose
    HWND lifts = nullptr;   // whose picture a drag takes out
    bool right = false;     // for a menu
    bool panning = false;
    bool over = false;      // it opened or closed the menu, or took a picture out: it does nothing more
    bool mouse = false;     // the strip has captured it
    std::optional<Clock::time_point> missed;   // since when its button is up, and its release hasn't come (ReleaseMissed)
} g_press;
struct Drag {               // the picture that is out, as the card (card.h)
    HWND window = nullptr;  // null: there is none
    D2D1_POINT_2F at{};     // the pointer, in DIPs
    float x = 0, y = 0;     // which point of the picture stays under it: 0 to 1 across and down
    Clock::time_point start;
    std::optional<Clock::time_point> back;   // since when it is on its way back to its place
} g_drag;
PanVelocity g_velocity;
std::optional<D2D1_POINT_2F> g_mouse;   // while it is over the strip

std::unique_ptr<ui::Layer> g_hintLayer, g_hintNames;   // the name is over the picture here too
struct Hint {
    HMONITOR monitor = nullptr;   // null: the cursor isn't at the corner
    ui::Monitor mon;
    HWND window = nullptr;        // what it shows. Null: there is no window to go to, and nothing on the screen
    HWND pressed = nullptr;       // what it showed as the first button went down on it
    HWND went = nullptr;          // where the last click went
    std::unique_ptr<LivePicture> picture;
    std::wstring title;
    wuc::SpriteVisual label{nullptr};
    SIZE size{};                  // Box's
    SIZE source{};                // as the picture was last placed: its window's size
    bool icon = false;            // ... and whether that was minimized
    Clock::time_point start, wentAt, looked;   // as it began to slide in; ... of that click; and of the last look at the windows
} g_hint;

double MsSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }
LONG Px(float dip) { return std::lround(dip * g_mon.scale); }
float Dip(LONG px) { return float(px) / g_mon.scale; }
SIZE Box(const ui::Monitor& mon) {   // every picture's, in pixels: the monitor's proportions in landscape, also in portrait
    const float high = look::kSwitcherPicture * mon.scale;
    return {std::lround(high * std::max(mon.w, mon.h) / std::min(mon.w, mon.h)), std::lround(high)};
}
LONG WidePx(const ui::Monitor& mon) { return Box(mon).cx + 2 * std::lround(look::kSwitcherGap * mon.scale); }   // the strip

int At(D2D1_POINT_2F p) {   // DIPs from the monitor's top left. An entry reaches halfway to the next
    if (p.x < 0 || p.x >= g_wide) return kNothing;
    if (Px(p.y) >= g_mon.px.bottom - g_mon.px.top - g_rowPx) return kStart;   // all of the row
    const LONG y = Px(p.y) + Px(g_scroll), half = Px(look::kSwitcherGap / 2);
    for (size_t i = 0; i < g_entries.size(); ++i)
        if (y >= g_entries[i].at.top - half && y < g_entries[i].at.bottom + half) return int(i);
    return kNothing;
}

int IndexOf(HWND w) {
    const auto i = std::find_if(g_entries.begin(), g_entries.end(), [w](const Entry& e) { return e.window == w; });
    return i == g_entries.end() ? kNothing : int(i - g_entries.begin());
}

void ShowLit() {   // the picture whose menu is open; else what a release would choose, or the mouse is over
    const int i = MenuOpen() ? IndexOf(g_menuOf) : g_press.down ? g_press.on : g_mouse ? At(*g_mouse) : kNothing;
    g_light.IsVisible(i == kStart);
    if (i == kStart) g_light.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(g_press.down ? look::kPressed : look::kHover));
    g_frame.IsVisible(i >= 0);
    if (i < 0) return;
    const RECT& r = g_entries[size_t(i)].at;
    const LONG line = Px(look::kSwitcherFrame);
    g_frame.Offset({Dip(r.left - line), Dip(r.top - line), 0});
    g_frameColor.Size({Dip(r.right - r.left + 2 * line), Dip(r.bottom - r.top + 2 * line)});
    g_frameInside.Offset({Dip(line), Dip(line), 0});
    g_frameInside.Size({Dip(r.right - r.left), Dip(r.bottom - r.top)});
}

RECT OnScreenAt(const Entry& e) {   // its picture, in pixels from the monitor's top left
    RECT at = e.at;
    OffsetRect(&at, Px(g_x), -Px(g_scroll));
    return at;
}

void SetAway(Entry& e, bool away) {
    e.away = away;
    if (e.label) e.label.IsVisible(!away);
}

void PutBack() {   // the picture that is out, to its place. Nothing if it is on its way already
    if (!g_drag.window || g_drag.back) return;
    g_drag.back = Clock::now();
    if (const int i = IndexOf(g_drag.window); i >= 0) LeaveCard(OnScreenAt(g_entries[size_t(i)]), kPutBackMs);
}

void EndDrag() {   // at once, wherever the picture is
    if (!g_drag.window) return;
    g_drag = {};
    CloseCard();
    for (Entry& e : g_entries) SetAway(e, false);
}

void Unpress() {
    KillTimer(g_layer->Hwnd(), kHoldTimer);
    PutBack();
    if (std::exchange(g_press, {}).mouse) ReleaseCapture();   // after that: it tells the strip so
    ShowLit();
}

// Beside the monitor the windows of the strip take no input. The names' never does.
void SetAside(bool aside) {
    for (const ui::Layer* layer : {g_layer.get(), g_row.get()}) {
        RECT r{};
        GetWindowRect(layer->Hwnd(), &r);
        const LONG x = g_mon.px.left - (aside ? r.right - r.left : 0);
        if (r.left != x) SetWindowPos(layer->Hwnd(), nullptr, x, r.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
    }
}

void Place() {   // everything that moves, at once
    const LONG x = Px(g_x), y = Px(g_scroll);
    if (g_state == State::Coming || g_state == State::Leaving) SetAside(x <= -Px(g_wide));   // then nothing of it shows
    g_panel.Offset({Dip(x), 0, 0});
    g_namesPanel.Offset({Dip(x), 0, 0});
    g_rowPanel.Offset({float(x) / g_rowScale, 0, 0});
    g_list.Offset({0, Dip(-y), 0});
    g_namesList.Offset({0, Dip(-y), 0});
    for (const Entry& e : g_entries)
        if (e.picture) e.picture->Place(OnScreenAt(e), e.away ? 0 : 255);
    ShowLit();   // another one may be under the mouse now
}

LONG BandPx(const ui::Monitor& mon) { return std::lround(look::kSwitcherBand * mon.scale); }

wuc::SpriteVisual NameOn(const std::wstring& title, const ui::Monitor& mon, bool marked = false) {   // the band over a picture's bottom, with the name
    const float wide = float(Box(mon).cx) / mon.scale, high = float(BandPx(mon)) / mon.scale;
    const uint32_t band = marked ? CurrentSettings().startAccent : look::kSwitcherBandColor;
    return ui::Sprite(wide, high, mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, wide, high}, band);
        ui::Text(dc, title, look::kSwitcherName, DWRITE_FONT_WEIGHT_NORMAL, {look::kSwitcherNamePad, 0, wide - look::kSwitcherNamePad, high},
                 marked ? ButtonTextColor(band) : look::kText, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
}

void PlaceLabel(const Entry& e) {
    if (e.label) e.label.Offset({Dip(e.at.left), Dip(e.at.bottom - BandPx(g_mon)), 0});
}

void DropLabel(Entry& e) {
    if (e.label) g_namesList.Children().Remove(e.label);
    e.label = nullptr;
}

void MakeLabel(Entry& e) {
    DropLabel(e);
    e.wants = WantsAttention(e.window);
    e.label = NameOn(e.title, g_mon, e.wants);
    g_namesList.Children().InsertAtTop(e.label);
    PlaceLabel(e);
}

void Arrange() {   // where each picture belongs, one below the other
    const SIZE box = Box(g_mon);
    const LONG gap = Px(look::kSwitcherGap);
    LONG y = gap;
    for (Entry& e : g_entries) {
        e.at = {gap, y, gap + box.cx, y + box.cy};
        PlaceLabel(e);
        y = e.at.bottom + gap;
    }
    g_end = std::max(0.0f, Dip(y - (g_mon.px.bottom - g_mon.px.top - g_rowPx)));   // the last one can come out from under Start's row
}

bool Fill() {   // pictures and titles for what is in the sight or half a screen from it, none for what is far. True: there is more to do
    const auto start = Clock::now();
    const LONG top = Px(g_scroll), h = g_mon.px.bottom - g_mon.px.top;
    const auto within = [top, h](const Entry& e, LONG beyond) { return e.at.bottom > top - beyond && e.at.top < top + h + beyond; };
    for (Entry& e : g_entries) {
        if (!e.label || within(e, h)) continue;
        DropLabel(e);
        e.picture.reset();
    }
    for (const LONG beyond : {0L, h / 2})   // what is in the sight first
        for (Entry& e : g_entries) {
            if (e.label || !within(e, beyond)) continue;
            if (MsSince(start) >= kFillMs) return true;
            MakeLabel(e);
            e.picture = std::make_unique<LivePicture>(g_layer->Hwnd(), e.window);
            if (e.picture->Source().cx <= 0) e.picture.reset();
        }
    return false;
}

void Empty() {
    for (Entry& e : g_entries) DropLabel(e);
    g_entries.clear();   // their pictures too
}

void Hide() {
    const auto start = Clock::now();
    EndDrag();
    g_state = State::Hidden;
    g_under = 0;
    g_names->Hide();   // first: it would show without what it lies on
    g_layer->Hide();
    g_row->Hide();
    Empty();
    g_x = -g_wide;   // the next opening shows nothing before its first frame
    Place();
    g_stepMs = std::max(g_stepMs, MsSince(start));
    Log("switcher: closed, the longest step %.1f ms", g_stepMs);
}

void Scrolled() {   // where the list is by now, if it runs by itself
    if (g_run.kind == Run::None) return;
    const float ms = float(MsSince(g_run.start));
    if (g_run.kind == Run::Glide) {
        g_scroll = GlideAt(g_run.from, g_run.velocity, ms, g_end);
        if (GlideOver(g_run.velocity, ms) || g_scroll == (g_run.velocity < 0 ? 0 : g_end)) g_run.kind = Run::None;
    } else {
        const bool on = ms < float(motion::kNotchMs);
        g_scroll = on ? g_run.from + (g_run.to - g_run.from) * MainCurveAt(ms / float(motion::kNotchMs)) : g_run.to;
        if (!on) g_run.kind = Run::None;
    }
}

bool ReleaseMissed() {   // the pressed pointer has gone, and its release will never come
    if (PointerInputWaiting()) {   // it may be among that: a frame's message comes first
        g_press.missed.reset();
        return false;
    }
    if (g_press.mouse) {   // another window can have got it: then GetPointerInfo doesn't tell
        // The button is up a moment before its release gets here: so not at the first look.
        if (ui::MouseButtonHeld()) g_press.missed.reset();
        else if (!g_press.missed) g_press.missed = Clock::now();
        return g_press.missed && MsSince(*g_press.missed) >= kMissedMs;
    }
    POINTER_INFO pi{};
    if (GetPointerInfo(g_press.id, &pi)) return !(pi.pointerFlags & POINTER_FLAG_INCONTACT);
    const DWORD error = GetLastError();
    return error == ERROR_INVALID_PARAMETER || error == ERROR_ACCESS_DENIED;   // the latter: it is another thread's now
}

void Carry() {   // the card is where the pointer has it, or on its way back
    if (!g_drag.window) return;
    if (!CardOpen()) return EndDrag();   // it has arrived, or its window has closed
    if (g_drag.back) {
        if (const int i = IndexOf(g_drag.window); i >= 0 && MsSince(*g_drag.back) >= kPutBackMs - kArrivesMs) SetAway(g_entries[size_t(i)], false);
        return;
    }
    const SIZE from = Box(g_mon), to = CardSize();
    const float grown = MainCurveAt(float(std::min(MsSince(g_drag.start) / kLiftMs, 1.0)));
    const LONG wide = from.cx + std::lround(float(to.cx - from.cx) * grown), high = from.cy + std::lround(float(to.cy - from.cy) * grown);
    const LONG left = Px(g_drag.at.x) - std::lround(g_drag.x * float(wide)), top = Px(g_drag.at.y) - std::lround(g_drag.y * float(high));
    MoveCard({left, top, left + wide, top + high});
    AimCard({Px(g_drag.at.x), Px(g_drag.at.y)}, Px(g_wide));
}

void SlideTo(float x) { g_slide = {g_x, x, Clock::now()}; }

void PrepareRow() {   // drawn on every opening, as the charms are: a new graphics device or DPI never leaves it blank
    const ui::Monitor mon = ui::MonitorOf(g_monitor, 1);
    const float side = float(g_rowPx) / mon.scale, wide = float(Px(g_wide)) / mon.scale, top = ui::Snap(mon.h - side, mon.scale);
    const wuc::SpriteVisual back = ui::Fill(wide, side, look::kSwitcherColor);
    g_light.Size({side, side});
    const wuc::SpriteVisual logo = ui::Sprite(side, side, mon.scale, [side](ID2D1DeviceContext* dc) {
        ui::StartLogo(dc, {0, 0, side, side}, side * look::kStartTipLogo, look::kText);
    });
    g_rowPanel.Children().RemoveAll();
    for (const wuc::SpriteVisual& v : {back, g_light, logo}) {
        v.Offset({0, top, 0});
        g_rowPanel.Children().InsertAtTop(v);
    }
    g_row->Place(g_monitor, {0, top, wide, mon.h}, 1);
}

constexpr int kPrepared = 4;

void Prepare() {   // the next step of putting its windows up, with nothing to be seen on them yet. Each can take some ms
    const auto up = [](ui::Layer& layer, float bottom) {
        layer.Place(g_monitor, {0, 0, g_wide, bottom}, SwitcherScale());
        layer.Show(false);
    };
    switch (g_ready++) {
    case 0: PrepareRow(); break;
    case 1: up(*g_layer, g_mon.h); break;
    case 2: up(*g_names, g_mon.h - Dip(g_rowPx)); break;
    case 3:
        g_row->Show(false);
        RaiseEdges();
    }
}

bool Frame() {   // one frame of whatever moves. False: nothing does any more
    if (g_state == State::Hidden) return false;
    const auto start = Clock::now();
    if (g_under > 0 && --g_under == 0) {
        Hide();
        return false;
    }
    const bool coming = g_state == State::Coming;
    if (coming && g_ready < kPrepared) {   // one per frame, under the finger
        Prepare();
        SetAside(true);
        SlideTo(g_x);   // only now: it comes from there
        g_stepMs = std::max(g_stepMs, MsSince(start));
        return true;
    }
    const float t = float(MsSince(g_slide.start) / (coming ? kComesMs : double(motion::kEdgeUiMs)));
    const float to = coming ? g_wide * (g_share - 1) : g_slide.to;
    g_x = t < 1 ? g_slide.from + (to - g_slide.from) * MainCurveAt(t) : to;
    if (g_state == State::Leaving && g_under == 0 && (t >= 1 || g_slide.from == g_slide.to)) {   // the latter: nothing of it had come yet
        // One window per frame, as in Prepare: each takes a ms or more, and the next finger may be swiping by now.
        ui::Layer* const next = IsWindowVisible(g_layer->Hwnd()) ? g_layer.get() : IsWindowVisible(g_row->Hwnd()) ? g_row.get() : nullptr;
        if (!next) {
            Hide();   // the names, and it is over
            return false;
        }
        next->Hide();
        if (next == g_row.get()) Empty();
        g_stepMs = std::max(g_stepMs, MsSince(start));
        return true;
    }
    Scrolled();
    const bool more = Fill();
    if (g_drag.window && !g_drag.back && ReleaseMissed()) {   // Look would be late: the card covers the screen
        EndDrag();
        Unpress();
    }
    Carry();
    Place();
    g_stepMs = std::max(g_stepMs, MsSince(start));
    return more || t < 1 || g_under > 0 || g_run.kind != Run::None || g_press.panning || g_drag.window;
}

bool Kick() {   // from the next frame on. False: there is no frame clock
    if (!g_moving) g_moving = EveryFrame([](double) { return g_moving = Frame(); });
    return g_moving;
}

std::wstring TitleOf(HWND w) {
    wchar_t title[256] = L"";
    InternalGetWindowText(w, title, 256);   // doesn't ask the window, which may hang
    return title;
}

void Add(HWND w) { g_entries.push_back({.window = w, .title = TitleOf(w)}); }

void Look() {   // what has opened, closed, or changed its title or its mark since
    if (g_press.down && ReleaseMissed()) Unpress();
    if (MenuOpen()) {   // it is beside its picture, so nothing moves until it closes; the next look comes right then
        if (SwitchableOf(g_menuOf) != g_menuOf) CloseMenu(true);   // its window has gone
        return;
    }
    if (g_press.down || g_moving) return;   // nothing jumps under a finger, or in a scroll: the next look
    const std::vector<HWND> open = SwitchableWindows();
    bool other = false;
    for (Entry& e : g_entries) {
        if (std::find(open.begin(), open.end(), e.window) == open.end()) {
            DropLabel(e);
            e.window = nullptr;
            other = true;
            continue;
        }
        if (std::wstring title = TitleOf(e.window); title != e.title || WantsAttention(e.window) != e.wants) {
            e.title = std::move(title);
            if (e.label) MakeLabel(e);
        }
    }
    std::erase_if(g_entries, [](const Entry& e) { return !e.window; });
    for (const HWND w : open) {
        if (w == g_front || IndexOf(w) != kNothing || !HasPicture(w)) continue;
        Add(w);
        other = true;
    }
    if (other) {   // the topmost one in the sight stays where it is, as far as the list's ends let it
        const LONG scrolled = Px(g_scroll);
        const auto top = std::find_if(g_entries.begin(), g_entries.end(), [scrolled](const Entry& e) { return IsRectEmpty(&e.at) || e.at.bottom > scrolled; });
        const LONG was = top == g_entries.end() ? 0 : top->at.top;
        Arrange();
        if (was) g_scroll += Dip(top->at.top - was);
        g_scroll = std::clamp(g_scroll, 0.0f, g_end);
    }
    Kick();   // also for a picture whose window has another size now, or came back from minimized (LivePicture::Place)
}

void Leave() {   // what every way of closing begins with; what moves is the caller's
    g_state = State::Leaving;
    g_run = {};
    g_mouse.reset();
    KillTimer(g_layer->Hwnd(), kLookTimer);
    EndDrag();
    Unpress();
    CloseMenu(true);   // it gives the foreground back to the strip
    if (GetForegroundWindow() == g_layer->Hwnd()) ui::RestoreForeground();
    g_active = false;
    ResetSwitcherCorner();   // a cursor resting there doesn't bring it back
    RaiseEdges();            // a swipe from the left counts again
}

void Choose(int i, DropPlace place = DropPlace::Full) {
    if (i == kStart) {
        if (StartOpen()) CloseSwitcher(true);
        else Do(Action::Start, g_monitor);   // it closes the strip
        return;
    }
    // Its picture grows as the card does, from where it is, and the strip goes once the card covers that place.
    Entry& e = g_entries[size_t(i)];
    // Without a card, losing the foreground closes it.
    if (!GoWithCard(g_monitor, e.window, OnScreenAt(e), place) || !CardOpen()) return;
    if (place != DropPlace::Full) {   // the card leaves that place: the strip slides out, as after a drop
        SetAway(e, true);
        CloseSwitcher(true);
        return;
    }
    if (g_state == State::Open) Leave();   // else losing the foreground has closed it
    SlideTo(g_x);   // it stays where it is
    g_under = kUnderCard;
    Kick();
}

void Lift(D2D1_POINT_2F p) {   // the pressed picture comes out, and the pointer at p has it from here on
    KillTimer(g_layer->Hwnd(), kHoldTimer);
    g_press.on = kNothing;
    g_press.over = true;
    const int i = IndexOf(g_press.lifts);
    if (i < 0 || !OpenCard(g_monitor, g_press.lifts)) return;   // Windows gives no picture of it
    g_run = {};
    Entry& e = g_entries[size_t(i)];
    const RECT at = OnScreenAt(e);   // where the card begins
    g_drag = {.window = e.window, .at = p, .x = std::clamp(float(Px(p.x) - at.left) / float(at.right - at.left), 0.0f, 1.0f),
              .y = std::clamp(float(Px(p.y) - at.top) / float(at.bottom - at.top), 0.0f, 1.0f), .start = Clock::now()};
    SetAway(e, true);
    Carry();
    Kick();
}

bool Drop(D2D1_POINT_2F p) {   // false: let go over the strip, or Windows refused at once
    const HWND w = std::exchange(g_drag.window, nullptr);   // it is on its own from here: the strip closing doesn't take it along
    if (LandCard(AimCard({Px(p.x), Px(p.y)}, Px(g_wide)))) {
        CloseSwitcher(true);   // losing the foreground has, if it had it
        return true;
    }
    g_drag.window = w;
    return false;
}

void AskToClose(HWND w) {   // its entry goes when it has gone: an app can ask "Save?" first
    if (IndexOf(w) == kNothing || PostMessageW(w, WM_CLOSE, 0, 0)) return;
    const DWORD error = GetLastError();
    Log("switcher: Windows refused to close %ls (error %lu)", ExeName(w).c_str(), error);
    if (error == ERROR_ACCESS_DENIED && !std::exchange(g_told, true))
        NotifyStart(L"Windows doesn't let metro11 close apps that run as administrator.", L"The app is still open");
}

void OpenItsMenu(int i) {   // beside the strip, level with the picture's top, or with its bottom if there is no room below
    const Entry& e = g_entries[size_t(i)];
    g_run = {};   // it stays beside it
    g_menuOf = e.window;
    std::vector<MenuItem> items;
    const auto snap = [w = e.window](DropPlace place) {
        return [w, place] {
            if (const int i = IndexOf(w); i >= 0) Choose(i, place);
        };
    };
    if (CanSnap(e.window)) {
        if (g_mon.h > g_mon.w) items = {{L"Snap top", snap(DropPlace::Top)}, {L"Snap bottom", snap(DropPlace::Bottom)}};
        else items = {{L"Snap left", snap(DropPlace::Left)}, {L"Snap right", snap(DropPlace::Right)}};
    }
    items.push_back({L"Close", [w = e.window] { AskToClose(w); }});
    const float top = Dip(e.at.top - Px(g_scroll)), bottom = Dip(e.at.bottom - Px(g_scroll)), x = g_wide + 8;
    OpenMenu(g_monitor, SwitcherScale(), {x, bottom + 8, x, top - 8}, true, std::move(items),   // a menu keeps 8 DIP from its anchor
             g_layer->Hwnd(), [] { CloseSwitcher(true); });
    ShowLit();
}

void OnHold() {   // a finger or pen has been down for kHoldMs, maybe
    KillTimer(g_layer->Hwnd(), kHoldTimer);
    const int i = g_press.on;
    if (!g_press.down || i < 0) return;
    POINTER_INFO pi{};
    const bool down = GetPointerInfo(g_press.id, &pi) && (pi.pointerFlags & POINTER_FLAG_INCONTACT);
    const D2D1_POINT_2F p = g_layer->ToDip(pi.ptPixelLocation);
    g_press.on = kNothing;   // this late, lifting never chooses
    ShowLit();
    if (!down || std::hypot(p.x - g_press.at.x, p.y - g_press.at.y) >= look::kTapSlop) return;
    g_press.over = true;   // moving on doesn't scroll the picture away from its menu
    OpenItsMenu(i);
}

void OnPointer(UINT msg, WPARAM wp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const D2D1_POINT_2F p = info ? g_layer->ToDip(pi.ptPixelLocation) : D2D1_POINT_2F{};
    const bool finger = pi.pointerType == PT_TOUCH || pi.pointerType == PT_PEN;
    if (info) g_mouse = finger ? std::nullopt : std::optional(p);
    switch (msg) {
    case WM_POINTERDOWN: {
        const bool right = !IS_POINTER_FIRSTBUTTON_WPARAM(wp);
        POINTER_INFO old{};
        if (!info || (right && !IS_POINTER_SECONDBUTTON_WPARAM(wp))) return;   // the middle button does nothing
        // nor does a second finger; a release that never came doesn't block the next press
        if (g_press.down && g_press.id != id && GetPointerInfo(g_press.id, &old) && (old.pointerFlags & POINTER_FLAG_INCONTACT)) {
            PutBack();   // but a drag ends
            return;
        }
        Unpress();
        EndDrag();   // on its way back: what is pressed now may move
        CloseMenu(true);
        bool second = false;   // of a double tap on the menu's item
        const bool closed = MenuClosedBy(g_layer->Hwnd(), pi.ptPixelLocation, &second);
        const bool stops = finger && g_run.kind != Run::None;   // the list was still running: this touch only stops it
        if (finger) g_run = {};
        const int on = closed ? kNothing : At(p);
        const HWND lifts = on >= 0 && !right ? g_entries[size_t(on)].window : nullptr;
        g_press = {.down = true, .id = id, .at = p, .scroll = g_scroll, .on = stops ? kNothing : on, .lifts = lifts, .right = right,
                   .over = closed && !second, .mouse = lifts && !finger};
        if (g_press.mouse) SetCapture(g_layer->Hwnd());   // it can leave the strip with a picture; Windows does this for a finger
        g_velocity.Reset();
        g_velocity.Add(p.y, pi.dwTime);
        if (finger && !right && g_press.on >= 0) SetTimer(g_layer->Hwnd(), kHoldTimer, look::kHoldMs, nullptr);
        break;
    }
    case WM_POINTERUPDATE: {
        if (!g_press.down || id != g_press.id || !info) break;
        // No release of its own will come: it never came, or the mouse's button was let go while another is held.
        if (!(pi.pointerFlags & POINTER_FLAG_INCONTACT) ||
            (!finger && !(g_press.right ? IS_POINTER_SECONDBUTTON_WPARAM(wp) : IS_POINTER_FIRSTBUTTON_WPARAM(wp)))) {
            Unpress();
            return;
        }
        if (g_drag.window && !g_drag.back) {
            g_drag.at = p;
            Carry();
            return;
        }
        if (g_press.right || g_press.over) break;
        g_velocity.Add(p.y, pi.dwTime);
        const float dx = p.x - g_press.at.x, dy = p.y - g_press.at.y;
        // A finger pulls it out sideways, as up and down scrolls. The mouse doesn't drag the list, so it pulls any way.
        if (g_press.lifts && !g_press.panning && (finger ? dx >= kLiftDip && dx > std::abs(dy) : std::hypot(dx, dy) >= kLiftDip)) {
            Lift(p);
            return;
        }
        if (!finger) break;
        if (g_press.panning) {
            g_scroll = std::clamp(g_press.scroll - dy, 0.0f, g_end);
        } else if (std::hypot(dx, dy) >= look::kTapSlop) {   // no tap any more, nor a hold. Sideways it does nothing
            KillTimer(g_layer->Hwnd(), kHoldTimer);
            g_press.on = kNothing;
            if (std::abs(dy) < std::abs(dx)) break;
            g_press.panning = true;
            g_press.at = p;   // from here, so the list doesn't jump by the slop
            Kick();
        }
        break;
    }
    case WM_POINTERUP: {
        if (!g_press.down || id != g_press.id) return;
        if (g_drag.window && !g_drag.back && info && !IS_POINTER_CANCELED_WPARAM(wp) && Drop(p)) return;
        const Press press = g_press;
        Unpress();   // what is still out goes back
        if (!info || IS_POINTER_CANCELED_WPARAM(wp)) return;
        if (press.panning) {
            g_velocity.Add(p.y, pi.dwTime);   // a finger that stopped before lifting doesn't fling
            const float velocity = -g_velocity.Velocity();
            if (GlideOver(velocity, 0)) return;
            g_run = {.kind = Run::Glide, .from = g_scroll, .velocity = velocity, .start = Clock::now()};
            Kick();
            return;
        }
        // A finger or pen can lift past the slop with no update having reported it.
        if (press.on == kNothing || At(p) != press.on || (finger && std::hypot(p.x - press.at.x, p.y - press.at.y) >= look::kTapSlop)) return;
        if (!press.right) Choose(press.on);
        else if (press.on >= 0) OpenItsMenu(press.on);
        return;
    }
    default:   // WM_POINTERCAPTURECHANGED: its release won't come. For a mouse that the strip holds, WM_CAPTURECHANGED says so
        if (g_press.down && id == g_press.id && !g_press.mouse) Unpress();
        return;
    }
    ShowLit();
}

void OnWheel(int delta) {
    if (g_press.down) return;
    EndDrag();         // its place moves away
    CloseMenu(true);   // its picture too
    const ULONGLONG now = GetTickCount64();
    if (delta % WHEEL_DELTA) g_fineMs = now;
    if (g_fineMs && now - g_fineMs < kTouchpadMs) {   // Windows sends a touchpad's own run-out as well
        g_run = {};
        g_scroll = std::clamp(g_scroll - float(delta) * look::kTouchpadDip, 0.0f, g_end);
    } else if (!g_entries.empty()) {   // by an entry, on average
        const float entry = Dip(g_entries.back().at.bottom) / float(g_entries.size());
        const float from = g_run.kind == Run::Notch ? g_run.to : g_scroll;
        g_run = {.kind = Run::Notch, .from = g_scroll, .to = std::clamp(from - float(delta / WHEEL_DELTA) * entry, 0.0f, g_end), .start = Clock::now()};
    }
    Kick();
}

bool StripMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {   // both windows'
    if (g_state != State::Open) {   // a press on it as it goes doesn't take the foreground, or Windows would pick a window as it hides
        if (msg == WM_POINTERACTIVATE) result = PA_NOACTIVATE;
        else if (msg == WM_MOUSEACTIVATE) result = MA_NOACTIVATE;
        else return false;
        return true;
    }
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        OnPointer(msg, wp);
        return true;
    case WM_POINTERLEAVE:
        g_mouse.reset();
        ShowLit();
        return false;
    case WM_POINTERWHEEL:
    case WM_MOUSEWHEEL:
        OnWheel(GET_WHEEL_DELTA_WPARAM(wp));
        return true;
    case WM_KEYDOWN:   // not a repeat: maybe Esc still held from the menu
        if (wp != VK_ESCAPE || (HIWORD(lp) & KF_REPEAT)) return false;
        if (g_drag.window && !g_drag.back) PutBack();   // just the drag
        else CloseSwitcher(true);
        return true;
    case WM_CAPTURECHANGED:   // something took the mouse away: its release won't come
        if (g_press.mouse && HWND(lp) != g_layer->Hwnd()) Unpress();
        return false;
    case WM_TIMER:
        if (wp == kLookTimer) Look();
        else if (wp == kHoldTimer) OnHold();
        else return false;
        return true;
    case WM_ACTIVATE:   // Start's row never gets it. A tap or click outside made something else active: it closes, and the tap goes through
        g_active = LOWORD(wp) != WA_INACTIVE;
        if (g_active && !MenuOpen() && std::exchange(g_menuOf, nullptr)) {   // its menu has closed
            ShowLit();
            Look();
        }
        if (!g_active && !ui::IsOurs(reinterpret_cast<HWND>(lp))) CloseSwitcher(true);
        return false;
    }
    return false;
}

RECT HintAt() {   // in pixels from the monitor's top left: it slides in
    const float t = std::min(float(MsSince(g_hint.start)) / float(motion::kEdgeUiMs), 1.0f);
    const LONG x = std::lround(float(g_hint.size.cx) * (MainCurveAt(t) - 1));
    return {x, 0, x + g_hint.size.cx, g_hint.size.cy};
}

void PlaceHint() {   // the picture and the name on it, at once
    const RECT at = HintAt();
    g_hint.source = g_hint.picture->Source();
    g_hint.icon = IsIconic(g_hint.window) != FALSE;
    g_hint.picture->Place(at);
    g_hint.label.Offset({float(at.left) / g_hint.mon.scale, float(at.bottom - BandPx(g_hint.mon)) / g_hint.mon.scale, 0});
}

void NameHint() {
    g_hint.title = TitleOf(g_hint.window);
    g_hint.label = NameOn(g_hint.title, g_hint.mon);
    g_hintNames->Root().Children().RemoveAll();
    g_hintNames->Root().Children().InsertAtTop(g_hint.label);
}

void FollowHint() {   // in every frame for as long as it slides in. As long again after a change: a picture needs some frames then (LivePicture::Place)
    EveryFrame([start = g_hint.start](double ms) {
        if (!g_hint.picture || g_hint.start != start) return false;
        PlaceHint();
        return ms < double(motion::kEdgeUiMs);
    });
}

void SetHint(HWND w) {
    auto picture = w ? std::make_unique<LivePicture>(g_hintLayer->Hwnd(), w) : nullptr;
    const SIZE source = picture ? picture->Source() : SIZE{};
    g_hint.window = w;
    if (source.cx <= 0 || source.cy <= 0) {
        g_hintNames->Hide();
        g_hintLayer->Hide();
        g_hint.picture.reset();
        return;
    }
    const ui::Monitor mon = g_hint.mon = ui::MonitorOf(g_hint.monitor, SwitcherScale());
    g_hint.size = Box(mon);
    std::swap(g_hint.picture, picture);   // the old one goes only at the end
    NameHint();
    PlaceHint();
    for (const auto& layer : {g_hintLayer.get(), g_hintNames.get()}) {   // also over the card of the last click, which grows out from under it
        layer->Place(g_hint.monitor, {0, 0, float(g_hint.size.cx) / mon.scale, float(g_hint.size.cy) / mon.scale}, SwitcherScale());
        layer->Show(false);
    }
    RaiseEdges();
    FollowHint();
}

void DropHint() {
    if (!g_hint.monitor) return;
    g_hintNames->Hide();
    g_hintLayer->Hide();
    g_hint = {};
}

void LookAtHint(POINT cursor) {
    if (!g_hint.monitor) return;
    if (SplashOpen() || Dragging()) {
        CloseSwitcher(true);
        return;
    }
    // A cursor that is left there costs next to nothing: once the picture is in, a look now and then is enough. Not after a click,
    // until the next one shows. Whether the cursor has left is corners.cpp's, each time.
    const bool waits = g_hint.went && g_hint.window == g_hint.went;
    if (!waits && MsSince(g_hint.start) >= motion::kEdgeUiMs && MsSince(g_hint.looked) < kLookMs) return;
    g_hint.looked = Clock::now();
    if (g_hint.went) {
        if (WindowInFront() == g_hint.went) Recent().Went(uintptr_t(g_hint.went), GetTickCount64());   // the walk goes on while the mouse is here: the picture doesn't change by itself
        else if (MsSince(g_hint.wentAt) < kInFrontMs) return;   // not in front yet: PreviousWindow would take the user for back where they were
        else g_hint.went = nullptr;
    }
    const HWND w = PreviousWindow();
    const RECT corner = ui::MonitorOf(g_hint.monitor, 1).px;
    if (w == g_hint.window) {
        if (!g_hint.picture) return;
        const SIZE source = g_hint.picture->Source();
        const bool other = source.cx != g_hint.source.cx || source.cy != g_hint.source.cy || (IsIconic(w) != FALSE) != g_hint.icon;
        if (TitleOf(w) != g_hint.title) {   // as in Look
            NameHint();
            PlaceHint();
        }
        if (other) FollowHint();
    } else if (g_hint.picture || (cursor.x == corner.left && cursor.y == corner.top)) {   // with nothing there, the cursor may be on its way elsewhere
        SetHint(w);
    }
}

void TakeHint() {
    const HWND w = g_hint.window;
    if (!GoWithCard(g_hint.monitor, w, HintAt())) return;
    Recent().Went(uintptr_t(w), GetTickCount64());   // as by a swipe: the next click goes further back
    g_hint.went = w;
    g_hint.wentAt = Clock::now();
}

bool HintMessage(UINT msg, WPARAM wp, LPARAM, LRESULT&) {
    switch (msg) {
    case WM_POINTERDOWN:   // a right click does nothing, nor does one before it shows the next window
        g_hint.pressed = IS_POINTER_FIRSTBUTTON_WPARAM(wp) && g_hint.window != g_hint.went ? g_hint.window : nullptr;
        return true;
    case WM_POINTERUP: {   // on it, and it still shows the same: the click landed on our window, so Windows lets us take the foreground
        const HWND pressed = std::exchange(g_hint.pressed, nullptr);
        POINTER_INFO pi{};
        RECT r{};
        if (pressed && pressed == g_hint.window && !IS_POINTER_CANCELED_WPARAM(wp) && GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi) &&
            GetWindowRect(g_hintLayer->Hwnd(), &r) && PtInRect(&r, pi.ptPixelLocation))
            TakeHint();
        return true;
    }
    }
    return false;
}

void Create() {
    if (g_layer) return;
    g_hintLayer = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, HintMessage);
    g_layer = std::make_unique<ui::Layer>(0, StripMessage);
    g_row = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, StripMessage);
    for (auto* names : {&g_names, &g_hintNames}) {
        *names = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, nullptr);   // the last two: input goes through it
        SetLayeredWindowAttributes((*names)->Hwnd(), 0, 255, LWA_ALPHA);
    }
    for (const auto& layer : {g_names.get(), g_row.get()})   // so they stay over the strip when that is activated
        SetWindowLongPtrW(layer->Hwnd(), GWLP_HWNDPARENT, LONG_PTR(g_layer->Hwnd()));
    const auto c = ui::Compositor();
    g_panel = c.CreateContainerVisual();
    g_layer->Root().Children().InsertAtTop(g_panel);
    g_background = ui::Fill(1, 1, look::kSwitcherColor);
    g_panel.Children().InsertAtTop(g_background);
    g_list = c.CreateContainerVisual();
    g_panel.Children().InsertAtTop(g_list);
    g_frame = c.CreateContainerVisual();
    g_list.Children().InsertAtTop(g_frame);
    g_frameColor = ui::Fill(1, 1, 0);
    g_frame.Children().InsertAtTop(g_frameColor);
    g_frameInside = ui::Fill(1, 1, look::kSwitcherColor);
    g_frame.Children().InsertAtTop(g_frameInside);
    g_namesPanel = c.CreateContainerVisual();
    g_names->Root().Children().InsertAtTop(g_namesPanel);
    g_namesList = c.CreateContainerVisual();
    g_namesPanel.Children().InsertAtTop(g_namesList);
    g_rowPanel = c.CreateContainerVisual();
    g_row->Root().Children().InsertAtTop(g_rowPanel);
    g_light = ui::Fill(1, 1, look::kHover);
}

std::vector<uintptr_t> Others(HWND front) {   // what it lists
    std::vector<uintptr_t> open;
    for (const HWND w : SwitchableWindows())
        if (w != front && HasPicture(w)) open.push_back(uintptr_t(w));
    return open;
}

void List(HWND front, const std::vector<uintptr_t>& open) {   // the last used first
    Empty();
    g_front = front;
    for (const uintptr_t w : Recent().Order(open, GetTickCount64())) Add(HWND(w));
    Arrange();
    g_scroll = 0;
}

// What is in it, and where. Then it is coming, with none of it to be seen. False: there is nothing to list.
bool Settle(HMONITOR monitor) {
    const HWND front = WindowInFront();   // before one of ours changes that
    const std::vector<uintptr_t> open = Others(front);
    if (open.empty()) return false;
    Create();
    if (!Kick()) return false;   // nothing would ever move it
    CloseCharms(true);     // and any menu
    CloseAttention();
    ResetStartCorner();    // nor is the corner's tip up with it
    DropHint();
    g_monitor = monitor;
    g_mon = ui::MonitorOf(monitor, SwitcherScale());
    g_wide = Dip(WidePx(g_mon));
    g_x = -g_wide;
    g_rowScale = ui::MonitorOf(monitor, 1).scale;
    g_rowPx = StartTipSide(monitor);
    g_background.Size({g_wide, g_mon.h});
    g_frameColor.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(CurrentSettings().startAccent));
    List(front, open);
    g_under = 0;
    g_stepMs = 0;
    g_ready = 0;   // also for one that was on its way out: its windows stay up, out of sight, as hiding them would hold up the finger
    Place();
    g_state = State::Coming;
    return true;
}
}   // namespace

void WarmSwitcher() {
    Create();
    g_told = false;
}

bool SwitcherHint(HMONITOR monitor) {
    if (SwitcherOpen() || SplashOpen() || Dragging()) return false;
    Create();
    g_hint = {.monitor = monitor, .start = Clock::now()};
    SetHint(PreviousWindow());
    return true;
}

void PollSwitcher(POINT cursor) {
    LookAtHint(cursor);
    // The hidden taskbar comes up over it when the mouse reaches the bottom edge. As the corner's tip, it is shown after that.
    RECT row{};
    if (g_state == State::Open && !g_drag.window && GetWindowRect(g_row->Hwnd(), &row) && PtInRect(&row, cursor)) g_row->Show(false);   // not over the card
}

void OpenSwitcher(HMONITOR monitor, bool byMouse) {
    if (g_state == State::Open) return;
    const auto start = Clock::now();
    const bool came = g_state == State::Coming;
    if (!came && !Settle(monitor)) return;
    if (came) {   // the finger turned some time ago
        CloseCharms(true);
        if (const HWND front = WindowInFront(); front != g_front) List(front, Others(front));
    }
    while (g_ready < kPrepared) Prepare();
    SetAside(false);
    if (!byMouse) ResetSwitcherCorner();   // the cursor doesn't matter
    ui::RememberForeground();
    g_state = State::Open;
    g_active = g_layer->Show(true);
    RaiseEdges();
    SetTimer(g_layer->Hwnd(), kLookTimer, kLookMs, nullptr);
    SlideTo(0);
    Kick();
    Log("switcher: open with %zu windows in %.1f ms%s%s", g_entries.size(), MsSince(start), came ? ", with the finger" : "", g_active ? "" : "; Windows refused it the keyboard");
}

bool PeekSwitcher(HMONITOR monitor, float share) {
    if (g_state == State::Open) return false;
    const auto start = Clock::now();
    if (g_state != State::Coming) {
        const bool charms = CharmsShowing();   // no card has closed them (CardSwipeBegin)
        if (!Settle(monitor)) return false;
        if (charms) ui::RestoreForeground();
    } else if (std::abs(share - g_share) > kJump) {
        SlideTo(g_x);
    }
    g_share = share;
    g_stepMs = std::max(g_stepMs, MsSince(start));
    return Kick();
}

void EndPeek(bool animate) {
    if (g_state != State::Coming) return;
    g_state = State::Leaving;
    SlideTo(-g_wide);
    if (animate) Kick();
    else Hide();
}

void CloseSwitcher(bool animate) {
    DropHint();
    ResetSwitcherCorner();
    if (g_state == State::Hidden) return;
    if (g_state == State::Open) {
        Leave();
        SlideTo(-g_wide);
        Kick();
    }
    if (animate) return;   // one that comes with a finger ends with that
    CloseMenu(false);   // also if it is still fading
    Hide();
}

float SwitcherScale() { return CurrentSettings().switcherScale; }
float SwitcherWidth(HMONITOR monitor) {
    const float size = SwitcherScale();
    const ui::Monitor mon = ui::MonitorOf(monitor, size);
    return float(WidePx(mon)) / mon.scale * size;
}
bool SwitcherOpen() { return g_state == State::Open; }
bool SwitcherDragging() { return g_drag.window != nullptr; }
HWND SwitcherWindow() { return g_state == State::Open ? g_layer->Hwnd() : nullptr; }

void SwitcherForeground(HWND w) {   // a strip that Windows refused the foreground gets no WM_ACTIVATE: a tap outside shows up here
    if (g_state == State::Open && !g_active && w && !ui::IsOurs(w)) CloseSwitcher(true);
}
