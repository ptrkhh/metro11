#include "attention.h"
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>
#include <vector>
#include "app.h"
#include "apps.h"
#include "card.h"
#include "edges.h"
#include "files.h"
#include "images.h"
#include "launch.h"
#include "look.h"
#include "maximizer.h"
#include "motion.h"
#include "splash.h"
#include "start.h"
#include "switcher.h"
#include "taskbar.h"
#include "ui.h"
#include "windows.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr ULONGLONG kGoesOnMs = 3000;   // a blink so soon after the app's last one is the same call for attention
constexpr LONG kAwayMs = 1000;          // so long without any input, nobody is there to see the sign
constexpr ULONGLONG kPollMs = 100;      // counts at most from one poll to the next: the PC can have slept in between, or been locked
constexpr ULONGLONG kLookMs = 500;      // how often Windows is asked about full-screen programs while a sign is up
constexpr int kMostLooks = 60;          // so many polls, some 3 s, a sign waits for the taskbar to be hidden

UINT g_message = 0;    // Windows' to the app's window
HWND g_app = nullptr;  // null: the mode is off

struct Blinker {
    HWND window = nullptr;
    ULONGLONG blinkedMs = 0;   // the last time
    bool wants = false;
    bool sentAway = false;     // the user did that with its sign: none comes until it has been in front
};
std::vector<Blinker> g_blinkers;      // whose buttons have blinked
HWND g_due = nullptr;          // gets a sign with one of the next polls: the newest one that may have one
int g_looks = 0;               // so many polls have found it waiting for the taskbar

std::unique_ptr<ui::Layer> g_layer;
wuc::ContainerVisual g_panel{nullptr};   // its content; Offset.X slides it in and out
HWND g_of = nullptr;           // whose sign is up. Null: there is none, or it is on its way out
HMONITOR g_monitor = nullptr;
ULONGLONG g_seenMs = 0, g_polledMs = 0, g_lookedMs = 0;   // so long somebody could see it; the last poll; the last look (kLookMs)
unsigned g_generation = 0;     // so an old way out can't hide a newer sign

struct Press {
    UINT32 id;                 // the pointer that made it
    D2D1_POINT_2F at;
    bool right;                // with the right mouse button (or the pen's)
    bool swipes = false;       // a swipe from the left edge that began on the sign
};
std::optional<Press> g_press;

bool FullScreenProgram() {   // a maximized window is none, although it covers the screen while the taskbar hides itself
    QUERY_USER_NOTIFICATION_STATE state{};
    return !StartOpen() && SUCCEEDED(SHQueryUserNotificationState(&state)) &&   // Start lies over it
           (state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE);
}

bool InSight(HWND w) {   // snapped beside the one in front: a tap on a sign would break up the two
    const std::vector<HWND> others = OutOfSight();
    return std::find(others.begin(), others.end(), w) == others.end();
}

// The taskbar has to be hidden too. Not asked here: Windows can just have shown it, and the option hides it again within a poll or two.
bool MaySign(const Blinker& a) {   // a starting app's window can blink before the splash brings it to the front
    return a.wants && !a.sentAway && !SwitcherOpen() && !Swiping() && !SplashOpen() && a.window != WindowInFront() &&
           !FullScreenProgram() && !InSight(a.window);
}

auto Find(HWND w) {
    return std::find_if(g_blinkers.begin(), g_blinkers.end(), [w](const Blinker& a) { return a.window == w; });
}

bool InUse() {
    LASTINPUTINFO last{sizeof last};
    return GetLastInputInfo(&last) && LONG(GetTickCount() - last.dwTime) < kAwayMs;   // both start again after 49 days: the difference is right all the same
}

std::shared_ptr<const Pixels> IconOf(HWND w) {   // never asks the window, which may hang
    const auto apps = Apps();
    if (const App* app = AppOfWindow(w, *apps); app && app->icon) return app->icon;
    for (const HICON icon : {HICON(GetClassLongPtrW(w, GCLP_HICON)), LoadIconW(nullptr, IDI_APPLICATION)})
        if (Pixels p = IconPixels(icon); !p.Empty()) return std::make_shared<const Pixels>(std::move(p));
    return nullptr;
}

void Leave() {   // slides out
    if (!std::exchange(g_of, nullptr)) return;
    g_press.reset();
    const unsigned generation = ++g_generation;
    ui::Then([] { ui::Move(g_panel, L"Offset.X", -look::kSignWidth, motion::kEdgeUiMs); },
             [generation] {
                 if (generation == g_generation) g_layer->Hide();
             });
}

void SendAway() {   // the user does
    if (const auto app = Find(g_of); app != g_blinkers.end()) app->sentAway = true;
    Leave();
}

void ShowSign(HWND w) {   // in place of another app's
    const HWND front = WindowInFront();
    const HMONITOR monitor = MonitorFromWindow(front ? front : GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY);
    const ui::Monitor mon = ui::MonitorOf(monitor, SwitcherScale());
    const auto snap = [&mon](float dip) { return ui::Snap(dip, mon.scale); };
    const float wide = snap(look::kSignWidth), high = snap(look::kSignHeight), top = snap((mon.h - high) / 2), edge = wide - snap(look::kSignEdge);
    const wuc::SpriteVisual sign = ui::Sprite(wide, high, mon.scale, [&, icon = IconOf(w)](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, edge, high}, look::kSwitcherColor);
        ui::FillRect(dc, {edge, 0, wide, high}, CurrentSettings().startAccent);
        const float x = snap((edge - look::kSignIcon) / 2), y = snap((high - look::kSignIcon) / 2);
        if (icon) ui::Bitmap(dc, *icon, {x, y, x + look::kSignIcon, y + look::kSignIcon});
    });
    sign.Offset({0, top, 0});
    g_panel.Children().RemoveAll();
    g_panel.Children().InsertAtTop(sign);
    if (!IsWindowVisible(g_layer->Hwnd()) || monitor != g_monitor) ui::JumpX(g_panel, -wide);
    g_press.reset();
    ++g_generation;
    g_of = w;
    g_monitor = monitor;
    g_seenMs = 0;
    g_polledMs = g_lookedMs = GetTickCount64();
    g_layer->Place(monitor, {0, top, wide, top + high}, SwitcherScale());
    g_layer->Show(false);
    ui::Move(g_panel, L"Offset.X", 0, motion::kEdgeUiMs);
    Log("attention: a sign for %ls", ExeName(w).c_str());
}

void OnBlink(HWND from) {
    const HWND w = IsWindow(from) ? SwitchableOf(from) : nullptr;   // any program can have sent this
    if (!w) return;
    auto app = Find(w);
    if (app == g_blinkers.end()) app = g_blinkers.insert(app, {.window = w});
    const ULONGLONG now = GetTickCount64(), last = std::exchange(app->blinkedMs, now);
    if (w == WindowInFront() || w == SwitchableOf(GetForegroundWindow())) return;   // the latter: Start is still closing over it
    app->wants = true;
    if ((last && now - last <= kGoesOnMs) || !(TaskbarHidden() || CurrentSettings().hideTaskbar) || !MaySign(*app)) return;
    g_due = w;
    g_looks = 0;
}

void Take() {   // the tap landed on our window, so Windows lets us take the foreground
    const HWND w = g_of;
    const RECT mon = ui::MonitorOf(g_monitor, 1).px;
    RECT at{};
    GetWindowRect(g_layer->Hwnd(), &at);
    OffsetRect(&at, -mon.left, -mon.top);
    Leave();   // first: the card comes out of its place, over it
    GoWithCard(g_monitor, w, at);
}

void OnPointer(UINT msg, WPARAM wp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const D2D1_POINT_2F p = g_layer->ToDip(pi.ptPixelLocation);
    if (msg == WM_POINTERDOWN) {
        const bool first = IS_POINTER_FIRSTBUTTON_WPARAM(wp);
        g_press.reset();
        if (info && (first || IS_POINTER_SECONDBUTTON_WPARAM(wp))) g_press = {id, p, !first};   // the middle button does nothing
        return;
    }
    if (!g_press || g_press->id != id) return;
    const bool up = msg == WM_POINTERUP;
    if (!info || msg == WM_POINTERCAPTURECHANGED || IS_POINTER_CANCELED_WPARAM(wp) || (!up && !(pi.pointerFlags & POINTER_FLAG_INCONTACT))) {
        g_press.reset();   // its release won't come, or never came
        return;
    }
    const float dx = p.x - g_press->at.x, dy = p.y - g_press->at.y;
    if (!g_press->swipes && std::hypot(dx, dy) >= look::kTapSlop) {   // no tap any more
        const bool sideways = std::abs(dx) > std::abs(dy);
        if (sideways && dx > 0 && pi.pointerType == PT_TOUCH) {
            g_press->swipes = true;
        } else {
            g_press.reset();
            if (sideways && dx < 0) SendAway();
            return;
        }
    }
    if (!up) return;
    const Press press = *std::exchange(g_press, std::nullopt);
    if (press.swipes) OpenSwitcher(g_monitor);   // only now, as after a swipe from the edge: under the finger it would take too long
    else press.right ? SendAway() : Take();
}

bool SwipeHeld() {   // a finger swipes on the sign. Not if its release never came
    POINTER_INFO pi{};
    return g_press && g_press->swipes && GetPointerInfo(g_press->id, &pi) && (pi.pointerFlags & POINTER_FLAG_INCONTACT);
}

bool SignMessage(UINT msg, WPARAM wp, LPARAM, LRESULT&) {   // that a press takes no foreground is Layer's
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        if (g_of) OnPointer(msg, wp);
        return true;   // also what does nothing, or Windows could make a click of it
    }
    return false;
}
}   // namespace

void StartAttention(HWND app) {
    if (g_app) return;
    if (!g_layer) {
        g_layer = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, SignMessage);
        g_panel = ui::Compositor().CreateContainerVisual();
        g_layer->Root().Children().InsertAtTop(g_panel);
    }
    g_message = RegisterWindowMessageW(L"SHELLHOOK");
    if (RegisterShellHookWindow(app)) g_app = app;
    else Log("attention: Windows doesn't tell of blinking buttons (error %lu)", GetLastError());
}

void StopAttention() {
    if (!g_app) return;
    CloseAttention();
    DeregisterShellHookWindow(std::exchange(g_app, nullptr));
    g_blinkers.clear();
}

bool OnShellHook(UINT msg, WPARAM wp, LPARAM lp) {
    if (!g_message || msg != g_message) return false;
    if (g_app && wp == HSHELL_FLASH) OnBlink(HWND(lp));   // HSHELL_REDRAW without the high bit: a new title, or it has stopped
    return true;
}

bool WantsAttention(HWND w) {
    return std::any_of(g_blinkers.begin(), g_blinkers.end(), [w](const Blinker& a) { return a.window == w && a.wants; });
}

void AttentionForeground(HWND w) {
    if (g_blinkers.empty()) return;
    const HWND seen = SwitchableOf(w);
    for (Blinker& a : g_blinkers)
        if (a.window == seen) a.wants = a.sentAway = false;
    if (g_due == seen) g_due = nullptr;
    if (g_of == seen) Leave();
}

void PollAttention() {
    std::erase_if(g_blinkers, [](const Blinker& a) { return !IsWindow(a.window); });
    AttentionForeground(GetForegroundWindow());   // it can have come there before it counted as a window: still cloaked
    if (g_due && !TouchedLately()) {   // drawing it can take too long for a finger that is down
        const auto app = Find(g_due);
        const bool may = app != g_blinkers.end() && MaySign(*app), hidden = TaskbarHidden();
        if (!may || hidden || !CurrentSettings().hideTaskbar || ++g_looks >= kMostLooks) g_due = nullptr;
        if (may && hidden) ShowSign(app->window);
    }
    if (!g_of) return;
    const ULONGLONG now = GetTickCount64(), since = now - std::exchange(g_polledMs, now);
    if (InUse()) g_seenMs += std::min(since, kPollMs);
    const bool looks = now - g_lookedMs >= kLookMs;
    if (looks) g_lookedMs = now;
    // The second: its window has gone. Under a full-screen program without input its time would never end.
    if ((g_seenMs >= motion::kSignMs && !SwipeHeld()) || SwitchableOf(g_of) != g_of || (looks && FullScreenProgram())) Leave();
}

void CloseAttention() {
    if (!g_layer) return;
    g_of = g_due = nullptr;
    g_press.reset();
    ++g_generation;
    g_layer->Hide();
}

HWND AttentionWindow() { return g_of ? g_layer->Hwnd() : nullptr; }
