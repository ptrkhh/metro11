#include "card.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include "app.h"
#include "charms.h"
#include "edges.h"
#include "files.h"
#include "maximizer.h"
#include "menu.h"
#include "motion.h"
#include "picture.h"
#include "snap.h"
#include "splash.h"
#include "start.h"
#include "start_edit.h"
#include "switcher.h"
#include "turn.h"
#include "ui.h"
#include "windows.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;
using Clock = std::chrono::steady_clock;

constexpr float kWidth = 0.4f;     // of the monitor's
constexpr double kLandMs = 250;    // it grows for so long
constexpr double kLandedMs = 300;  // and is gone by then, counted from letting go, also if its window isn't there
constexpr double kFrameMs = 17;    // about one frame
constexpr int kBackMs = 167;       // back out at the edge
constexpr float kShrinkDip = 200;  // from the top edge: on so much of the finger's way it shrinks from the window's size to the card's
constexpr float kOutline = 3;      // its line, in Start's accent, on a fill of 20% of that
constexpr uint32_t kOutlineFill = 0x33000000;
constexpr int kOutlineMs = 167;    // from one place to the next

struct Sent {                // what Windows was asked to do with a window
    bool comes = false;      // from another monitor, maybe still on its way
    bool maximize = false;
    std::shared_ptr<bool> snapping = std::make_shared<bool>(false);   // Windows is at it. That can end after the card
};

std::unique_ptr<ui::Layer> g_layer;
std::unique_ptr<ui::Layer> g_below;        // the next two's: they run on behind the switcher's strip, while the card lies over that [U]
wuc::SpriteVisual g_gap{nullptr};          // in the place of the window that was dragged down from the top edge: Start's background colour
wuc::ContainerVisual g_outline{nullptr};   // over that
wuc::CompositionNineGridBrush g_line{nullptr};   // it keeps its width as the outline changes its size
wuc::CompositionColorBrush g_fill{nullptr};
unsigned g_generation = 0;   // of what moves the card: a step of an older one ends
struct Card {
    HWND window = nullptr;   // null: there is no card
    HMONITOR monitor = nullptr;
    ui::Monitor mon;
    std::unique_ptr<LivePicture> picture;
    SIZE size{};             // CardSize
    RECT at{};
    bool held = false;       // until it lands or leaves
    DropPlace aim = DropPlace::Cancel;   // what the outline marks; Cancel: there is none
    struct {                 // of the finger that swiped it in from the left edge
        bool on = false;
        float x = 0, y = 0;  // where it is, in DIPs
        SwipePause pause;
    } swipe;
    struct {                 // of the finger that drags it down from the top edge, or the mouse by the title bar
        bool on = false, mouse = false;
        RECT window{};       // where the window is
        D2D1_POINT_2F from{-1, -1};   // where the finger or the mouse was as the card opened, DIPs; less than 0: not known yet
    } top;
    int shown = 0;           // frames with the picture
    // once it lands
    DropPlace place = DropPlace::Full;
    Sent sent;
    // for the log
    std::wstring program;
    int frames = 0;          // while it was held
    double openMs = 0, heldMs = 0;
    double gapMs = 0;        // the longest from one of those frames to the next
    double stepMs = 0;       // the longest the UI thread took for one frame, held or not
    double frontMs = -1;     // from letting go to its window being in front; -1: it wasn't
    const char* end = "closed under the finger";
} g_card;
struct Finger {              // that swiped in from the left edge, with a card or without: what it has of the switcher's strip
    HMONITOR monitor = nullptr;   // null: there is none, or its card has closed
    float strip = 0;         // the strip's width in DIPs; 0: it doesn't come
    SwipeReturn way;
} g_finger;

double MsSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

bool Run(std::function<bool(double ms)> step) {   // instead of what moved the card before. False: there is no frame clock
    return EveryFrame([generation = ++g_generation, step = std::move(step)](double ms) {
        if (generation != g_generation) return false;
        const auto start = Clock::now();
        const bool on = step(ms);
        if (on) g_card.stepMs = std::max(g_card.stepMs, MsSince(start));   // else the card has gone
        return on;
    });
}

void ShowBelow() {   // before there is anything in it, so nothing is seen of it on top
    if (IsWindowVisible(g_below->Hwnd())) return;
    const HWND strip = SwitcherWindow();
    g_below->Show(false);
    SetWindowPos(g_below->Hwnd(), strip ? strip : g_layer->Hwnd(), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void Show(const RECT& at) {
    g_card.at = at;
    if (!IsRectEmpty(&at)) g_card.picture->Place(at);
    if (++g_card.shown == 2 && g_card.top.on) {   // not before the picture is on the screen: the colour would flash
        ShowBelow();
        g_gap.IsVisible(true);
    }
}

RECT Mix(const RECT& from, const RECT& to, float way) {
    const auto at = [way](LONG a, LONG b) { return a + std::lround(float(b - a) * way); };
    return {at(from.left, to.left), at(from.top, to.top), at(from.right, to.right), at(from.bottom, to.bottom)};
}

RECT Between(const RECT& from, const RECT& to, double share) { return Mix(from, to, MainCurveAt(float(share))); }   // share: of the time

RECT PartOf(DropPlace place) {   // of the monitor's work area
    MONITORINFO mi{sizeof mi, g_card.mon.px, g_card.mon.px};
    GetMonitorInfoW(g_card.monitor, &mi);
    RECT r = mi.rcWork;
    OffsetRect(&r, -g_card.mon.px.left, -g_card.mon.px.top);
    const LONG across = (r.left + r.right) / 2, down = (r.top + r.bottom) / 2;
    if (place == DropPlace::Left) r.right = across;
    if (place == DropPlace::Right) r.left = across;
    if (place == DropPlace::Top) r.bottom = down;
    if (place == DropPlace::Bottom) r.top = down;
    return r;
}

bool Here() { return MonitorFromWindow(g_card.window, MONITOR_DEFAULTTONEAREST) == g_card.monitor; }

// Where the window is, or will be, by what is known in this frame.
RECT Destination() {
    const RECT work = PartOf(DropPlace::Full);
    const SIZE size = g_card.picture->Source();
    RECT r = VisibleFrame(g_card.window);
    // Else it is minimized, or was just restored or resized, and still has the rectangle of its icon or the old one.
    // Or it is still on its way from another monitor.
    const bool real = Here() && !IsIconic(g_card.window) && std::abs(r.right - r.left - size.cx) <= 2 && std::abs(r.bottom - r.top - size.cy) <= 2;
    // On its way to a half it is maximized, and to the bottom also at the top: neither is where it is going. The half itself can
    // be shorter: over the touch keyboard.
    if (g_card.place != DropPlace::Full && (*g_card.sent.snapping || !real)) return PartOf(g_card.place);
    if (WillMaximize(g_card.window) || (g_card.sent.maximize && !(real && IsZoomed(g_card.window)))) return work;
    OffsetRect(&r, -g_card.mon.px.left, -g_card.mon.px.top);
    if (!real) {
        // It comes back as big as its picture: if that isn't the whole screen, where to shows only then. Until then the card
        // grows where it is.
        const LONG x = (g_card.at.left + g_card.at.right - size.cx) / 2, y = (g_card.at.top + g_card.at.bottom - size.cy) / 2;
        r.left = std::max(work.left, std::min(x, work.right - size.cx));
        r.top = std::max(work.top, std::min(y, work.bottom - size.cy));
        r.right = r.left + size.cx;
        r.bottom = r.top + size.cy;
    }
    return r;
}

void Outline(DropPlace place) {
    const DropPlace was = std::exchange(g_card.aim, place);
    if (place == was) return;
    if (place == DropPlace::Cancel) {
        ui::Fade(g_outline, 0, motion::kPopupFadeMs);
        return;
    }
    const RECT r = PartOf(place);
    const float scale = g_card.mon.scale, left = float(r.left) / scale, top = float(r.top) / scale, wide = float(r.right - r.left) / scale,
                high = float(r.bottom - r.top) / scale;
    const std::pair<const wchar_t*, float> sides[] = {{L"Offset.X", left}, {L"Offset.Y", top}, {L"Size.X", wide}, {L"Size.Y", high}};
    if (was != DropPlace::Cancel) {
        for (const auto& [side, to] : sides) ui::Move(g_outline, side, to, kOutlineMs);
        return;
    }
    ShowBelow();
    for (const auto& [side, to] : sides) g_outline.StopAnimation(side);
    g_outline.Offset({left, top, 0});
    g_outline.Size({wide, high});
    ui::Fade(g_outline, 1, motion::kPopupFadeMs);
}

DropPlace AimAtSwipe() { return AimCard({std::lround(g_card.swipe.x * g_card.mon.scale), std::lround(g_card.swipe.y * g_card.mon.scale)}); }

void AimSwipe() {   // the switcher's strip and the outline. Once the finger has paused, only the one that letting go here brings
    const float x = g_card.swipe.x;
    const bool paused = g_card.swipe.pause.Paused();
    g_finger.way.Move(x, paused);
    if (g_finger.strip > 0 && g_finger.way.Turned() && !PeekSwitcher(g_finger.monitor, g_finger.way.Share(g_finger.strip))) g_finger.strip = 0;
    if (!paused) return;   // how it moves decides, not only the place
    if (x < kCardCommitDip) Outline(DropPlace::Cancel);
    else AimAtSwipe();
}

// In a TitleDrag the windows under the mouse must not hear of its moves and its button: g_below lies over them and takes those.
void Shield(bool on) {
    const LONG_PTR ex = GetWindowLongPtrW(g_below->Hwnd(), GWL_EXSTYLE);
    SetWindowLongPtrW(g_below->Hwnd(), GWL_EXSTYLE, on ? ex & ~LONG_PTR(WS_EX_TRANSPARENT) : ex | WS_EX_TRANSPARENT);
}

bool OpenTopCard(HMONITOR monitor, HWND window, bool mouse) {
    if (!OpenCard(monitor, window)) return false;
    const ui::Monitor& mon = g_card.mon;
    RECT r = VisibleFrame(window);
    OffsetRect(&r, -mon.px.left, -mon.px.top);
    // With the mouse's first step Windows makes a maximized window small, often before we hear of the drag. The end of the move
    // maximizes it again (maximizer.cpp), under the card: so that is where it is.
    if (mouse && Here() && !IsZoomed(window) && !IsWindowArranged(window)) {
        r = PartOf(DropPlace::Full);
        g_card.size = {std::lround(float(r.right - r.left) * kWidth), std::lround(float(r.bottom - r.top) * kWidth)};
    }
    g_card.top.on = true;
    g_card.top.mouse = mouse;
    g_card.top.window = r;
    g_gap.Brush(ui::Compositor().CreateColorBrush(ui::ColorOf(CurrentSettings().startBackground)));
    g_gap.Offset({float(r.left) / mon.scale, float(r.top) / mon.scale, 0});   // on another monitor than the window's, nothing is seen of it
    g_gap.Size({float(r.right - r.left) / mon.scale, float(r.bottom - r.top) / mon.scale});
    if (mouse) Shield(true);
    return true;
}

bool LeftButtonHeld() { return (GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON) & 0x8000) != 0; }

// No window has the mouse in a TitleDrag, so it is asked in every frame. False: this card is no longer held.
bool FollowMouse() {
    POINT at{};
    if (!GetCursorPos(&at) || (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {   // the secure desktop is up, or the user wants none of it
        TopSwipeEnd(SwipeResult::Lost);
        return false;
    }
    const bool held = LeftButtonHeld();
    const HMONITOR monitor = MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST);
    const bool other = monitor != g_card.monitor;
    if (other) {
        if (!OpenTopCard(monitor, g_card.window, true)) return false;
        g_card.top.from = {std::numeric_limits<float>::max(), 0};   // it has come far enough, wherever it is let go
    }
    const RECT& px = g_card.mon.px;
    TopSwipeTrack({float(at.x - px.left) / g_card.mon.scale, float(at.y - px.top) / g_card.mon.scale});
    if (held) return !other;   // the new card has frames of its own
    Shield(false);
    TopSwipeEnd(SwipeResult::Commit);
    return false;
}

bool Hold(double ms) {
    if (!IsWindow(g_card.window)) {   // its picture went with it
        CloseCard();
        return false;
    }
    if (g_card.top.mouse && !FollowMouse()) return false;
    ++g_card.frames;
    g_card.gapMs = std::max(g_card.gapMs, ms - g_card.heldMs);
    g_card.heldMs = ms;
    if (g_card.swipe.on && g_card.swipe.pause.Look(GetTickCount64(), PointerInputWaiting())) AimSwipe();
    Show(g_card.at);
    return true;
}

bool Send(HWND window, HMONITOR monitor, DropPlace place, Sent& sent) {   // to the front, to its place on that monitor. False: refused at once
    EndSnap();   // the last window's: it would fail now, and the user be told so
    sent.comes = MoveTo(window, monitor);
    if (place == DropPlace::Full) {
        sent.maximize = MaximizeAnyway(window);
        return GoTo(window, !sent.maximize && !sent.comes);   // MoveTo has restored it
    }
    *sent.snapping = true;
    SnapWindow(window, place, sent.comes ? monitor : nullptr, [snapping = sent.snapping](bool) { *snapping = false; });
    return *sent.snapping;
}
}   // namespace

void WarmCard() {
    if (g_layer) return;
    for (auto* layer : {&g_layer, &g_below}) {
        *layer = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, nullptr);   // the last two: input goes through it
        SetLayeredWindowAttributes((*layer)->Hwnd(), 0, 255, LWA_ALPHA);
    }
    const auto c = ui::Compositor();
    g_gap = c.CreateSpriteVisual();
    g_gap.IsVisible(false);
    g_below->Root().Children().InsertAtTop(g_gap);
    g_outline = c.CreateContainerVisual();
    g_outline.Opacity(0);
    g_below->Root().Children().InsertAtTop(g_outline);
    g_line = c.CreateNineGridBrush();
    g_line.IsCenterHollow(true);
    g_fill = c.CreateColorBrush();
    for (const wuc::CompositionBrush& brush : {g_fill.as<wuc::CompositionBrush>(), g_line.as<wuc::CompositionBrush>()}) {
        const wuc::SpriteVisual v = c.CreateSpriteVisual();
        v.RelativeSizeAdjustment({1, 1});
        v.Brush(brush);
        g_outline.Children().InsertAtTop(v);
    }
}

bool OpenCard(HMONITOR monitor, HWND window) {
    CloseCard();
    const auto start = Clock::now();
    WarmCard();
    auto picture = std::make_unique<LivePicture>(g_layer->Hwnd(), window);
    const SIZE source = picture->Source();
    if (source.cx <= 0 || source.cy <= 0) return false;
    const ui::Monitor mon = ui::MonitorOf(monitor, 1);   // edges and their fingers are in Windows' DIPs
    const float w = float(mon.px.right - mon.px.left), h = float(mon.px.bottom - mon.px.top);
    const float scale = std::min(w * kWidth / float(source.cx), h / float(source.cy));   // a narrow window's is as high as the monitor at most
    g_card.window = window;
    g_card.monitor = monitor;
    g_card.mon = mon;
    g_card.picture = std::move(picture);
    g_card.size = {std::lround(float(source.cx) * scale), std::lround(float(source.cy) * scale)};
    g_card.held = true;
    g_card.program = ExeName(window);
    if (!Run(Hold)) {   // nothing would ever move the card, or close it
        g_card = {};
        return false;
    }
    const uint32_t accent = CurrentSettings().startAccent;
    g_line.Source(ui::Compositor().CreateColorBrush(ui::ColorOf(accent)));
    g_line.SetInsets(ui::Snap(kOutline, mon.scale));
    g_fill.Color(ui::ColorOf((accent & 0xFFFFFF) | kOutlineFill));
    g_below->Place(monitor, {0, 0, mon.w, mon.h}, 1);
    g_layer->Place(monitor, {0, 0, mon.w, mon.h}, 1);
    g_layer->Show(false);
    RaiseEdges();
    g_card.openMs = MsSince(start);
    return true;
}

SIZE CardSize() { return g_card.size; }

void MoveCard(const RECT& at) {
    if (g_card.held) g_card.at = at;
}

DropPlace AimCard(POINT at, LONG strip) {
    if (!g_card.held) return DropPlace::Cancel;
    const RECT& mon = g_card.mon.px;   // as the card opened: so is which way it counts
    const DropPlace place = PlaceAt(float(at.x), float(at.y), float(mon.right - mon.left), float(mon.bottom - mon.top), float(strip), CanSnap(g_card.window));
    Outline(place);
    return place;
}

bool LandCard(DropPlace place) {
    if (!g_card.held || place == DropPlace::Cancel) return false;
    const auto letGo = Clock::now();
    const HWND window = g_card.window;
    const bool start = StartOpen();
    Sent sent;
    if (!Send(window, g_card.monitor, place, sent)) return false;
    if (g_card.window != window) return true;   // closed meanwhile
    Outline(DropPlace::Cancel);
    g_card.held = false;
    g_card.place = place;
    g_card.sent = std::move(sent);
    g_card.end = place == DropPlace::Left ? "dropped left" : place == DropPlace::Right ? "dropped right" : place == DropPlace::Top ? "dropped at the top" :
                 place == DropPlace::Bottom ? "dropped at the bottom" : "landed";
    if (!g_card.sent.comes && !Here()) {   // it is in front, but not here
        CloseCard();
        return true;
    }
    Run([letGo, start, from = g_card.at, to = Destination(), fromMs = 0.0](double ms) mutable {
        const HWND w = g_card.window;
        const bool front = !IsIconic(w) && SwitchableOf(GetForegroundWindow()) == w;
        if (front && g_card.frontMs < 0) g_card.frontMs = MsSince(letGo);
        const RECT now = Destination();
        const bool there = EqualRect(&g_card.at, &now);   // since the last frame
        const bool filled = Here() && !*g_card.sent.snapping && (g_card.sent.maximize ? IsZoomed(w) != FALSE : FillsScreen(w));
        if (MsSince(letGo) >= kLandedMs - kFrameMs || !IsWindow(w) || (ms >= kLandMs && there && front && filled)) {
            if (start && !StartOpen()) CloseStart(false);   // its background would still be fading, over the window
            CloseCard();
            return false;
        }
        if (!EqualRect(&now, &to)) {   // on from here, in the time that is left
            from = g_card.at;
            to = now;
            fromMs = ms;
        }
        Show(ms < kLandMs ? Between(from, to, (ms - fromMs) / (kLandMs - fromMs)) : to);
        return true;
    });
    return true;
}

void LeaveCard(const RECT& to, int ms) {
    if (!g_card.held) return;
    Outline(DropPlace::Cancel);
    g_card.held = false;
    g_card.end = "back";
    Run([from = g_card.at, to, all = double(ms)](double ms) {
        if (ms < all) {
            Show(Between(from, to, ms / all));
            return true;
        }
        CloseCard();
        return false;
    });
}

bool GoWithCard(HMONITOR monitor, HWND window, const RECT& from, DropPlace place) {
    if (!OpenCard(monitor, window)) {
        Sent sent;
        return Send(window, monitor, place, sent);
    }
    MoveCard(from);
    if (LandCard(place)) return true;
    LeaveCard(from, 0);
    return false;
}

bool CardOpen() { return g_card.window != nullptr; }

void CloseCard() {
    if (!g_card.window) return;
    ++g_generation;
    g_below->Hide();   // first: the picture still covers the colour's place
    g_layer->Hide();
    ui::JumpOpacity(g_outline, 0);
    g_gap.IsVisible(false);
    Shield(false);
    const Card card = std::exchange(g_card, Card{});
    if (card.held && card.swipe.on) {   // under the finger: the strip goes with it
        g_finger = {};
        EndPeek(false);
    }
    Log("card: %ls %s, open in %.1f ms, %d frames in %.0f ms, at most %.1f ms apart, the longest step %.1f ms; in front after %.0f ms",
        card.program.c_str(), card.end, card.openMs, card.frames, card.heldMs, card.gapMs, card.stepMs, card.frontMs);
}

bool CardSwipeBegin(HMONITOR monitor) {
    if (SplashOpen() || Dragging() || SwitcherOpen()) return false;
    const auto start = Clock::now();
    const HWND window = PreviousWindow();
    if (!window) {   // two apps side by side and no other: Back opens the strip all the same, which has the other one
        g_finger = {.monitor = monitor, .strip = SwitcherWidth(monitor)};
        return true;
    }
    const bool charms = CharmsShowing();
    CloseCharms(true);   // and any menu
    if (charms) ui::RestoreForeground();
    if (!OpenCard(monitor, window)) return false;
    g_card.openMs = MsSince(start);   // all that the finger waited for
    g_card.swipe.on = true;           // its first place comes right after this
    g_finger = {.monitor = monitor, .strip = SwitcherWidth(monitor)};
    return true;
}

void CardSwipeTrack(D2D1_POINT_2F finger) {   // the card's right edge and its middle stay at the finger
    const SIZE size = g_card.size;
    const LONG right = std::lround(finger.x * g_card.mon.scale), top = std::lround(finger.y * g_card.mon.scale) - size.cy / 2;
    MoveCard({right - size.cx, top, right, top + size.cy});
    g_card.swipe.x = finger.x;
    g_card.swipe.y = finger.y;
    g_card.swipe.pause.Move(finger.x, finger.y, GetTickCount64());
    AimSwipe();
}

void CardSwipeEnd(SwipeResult result) {
    const Finger finger = std::exchange(g_finger, {});
    result = finger.way.Up(result);
    if (!g_card.held || !g_card.swipe.on) {   // there was none, or it closed under the finger
        if (finger.monitor && result == SwipeResult::Back) OpenSwitcher(finger.monitor);   // nothing if there is no other window at all
        else EndPeek(true);
        return;
    }
    const HWND window = g_card.window;
    DropPlace place = result == SwipeResult::Commit ? DropPlace::Full : DropPlace::Cancel;
    if (g_card.swipe.pause.Paused() && (result == SwipeResult::Commit || result == SwipeResult::Cancel))   // not if the touch was lost
        place = g_card.swipe.x < kCardCommitDip ? DropPlace::Cancel : AimAtSwipe();
    if (LandCard(place)) {
        Recent().Went(uintptr_t(window), GetTickCount64());
        EndPeek(true);
        return;
    }
    const RECT at = g_card.at;
    LeaveCard({at.left - at.right, at.top, 0, at.bottom}, kBackMs);
    if (result == SwipeResult::Back) OpenSwitcher(finger.monitor);
    else EndPeek(true);
}

bool TopSwipeBegin(HMONITOR monitor, D2D1_POINT_2F down) {
    if (StartOpen() || SplashOpen() || SwitcherOpen() || CharmsShowing() || MenuOpen()) return false;
    const ui::Monitor mon = ui::MonitorOf(monitor, 1);
    const POINT at{mon.px.left + std::lround(down.x * mon.scale), mon.px.top + std::lround(down.y * mon.scale)};
    if (WindowsViewAt(at)) return false;
    for (const HWND w : SwitchableWindows()) {   // the topmost there, also if another one is in front
        const RECT r = VisibleFrame(w);
        if (IsIconic(w) || !PtInRect(&r, at)) continue;
        return OpenTopCard(monitor, w, false);
    }
    return false;
}

void TitleDrag(HWND w) {
    if (TouchedLately() || !LeftButtonHeld() || SwitchableOf(w) != w || !CanSnap(w)) return;
    if (StartOpen() || SplashOpen() || SwitcherOpen() || CharmsShowing() || MenuOpen() || CardOpen()) return;
    CURSORINFO cursor{sizeof cursor};
    if (!GetCursorInfo(&cursor)) return;
    for (const LPCWSTR size : {IDC_SIZEWE, IDC_SIZENS, IDC_SIZENWSE, IDC_SIZENESW})
        if (cursor.hCursor == LoadCursorW(nullptr, size)) return;   // by its border
    if (!PostMessageW(w, WM_CANCELMODE, 0, 0)) return;   // an administrator's
    OpenTopCard(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), w, true);
}

void TopSwipeTrack(D2D1_POINT_2F finger) {
    auto& top = g_card.top;
    if (!g_card.held || !top.on) return;   // it closed under the finger
    if (top.from.x < 0) top.from = finger;
    const float way = top.mouse ? std::hypot(finger.x - top.from.x, finger.y - top.from.y) : finger.y - top.from.y;
    // It begins on the window's own pixels, wherever the finger is by then, and at the end its top middle is at the finger. In
    // between each of its sides is so much of the way from the one place to the other: the finger is always on it.
    const LONG x = std::lround(finger.x * g_card.mon.scale), y = std::lround(finger.y * g_card.mon.scale), left = x - g_card.size.cx / 2;
    const RECT card{left, y, left + g_card.size.cx, y + g_card.size.cy};
    MoveCard(Mix(top.window, card, std::clamp(way / kShrinkDip, 0.0f, 1.0f)));
    if ((top.mouse ? way : finger.y) >= SwipeParams{}.commitDip) AimCard({x, y});
    else Outline(DropPlace::Cancel);   // let go here, it goes back
}

void TopSwipeEnd(SwipeResult result) {
    if (!g_card.held || !g_card.top.on) return;
    if (!LandCard(result == SwipeResult::Commit ? g_card.aim : DropPlace::Cancel)) LeaveCard(g_card.top.window, int(kLandMs));   // where the outline is
}
