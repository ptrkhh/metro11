#include "splash.h"
#include <winrt/Windows.Foundation.Numerics.h>
#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include "app.h"
#include "attention.h"
#include "charms.h"
#include "edges.h"
#include "files.h"
#include "launch.h"
#include "launch_wait.h"
#include "look.h"
#include "maximizer.h"
#include "motion.h"
#include "new_apps.h"
#include "start.h"
#include "window_picture.h"
#include "windows.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr UINT_PTR kLookTimer = 1, kHideTimer = 2;
constexpr UINT kLookMs = 50;
constexpr int kTakeBacks = 5;   // for one launch; an app that comes forward more often closes the charms
constexpr UINT kHideMs = motion::kSplashFadeMs + 100;   // then a fade ends without its animation, which stalls while locked

std::unique_ptr<ui::Layer> g_layer;
bool g_open = false, g_fading = false;   // up for a launch; on its way out. Never both
unsigned g_generation = 0;   // so an older launch's message or animation can't touch a newer splash
std::function<void()> g_covered;   // OpenSplash's; null once it has run

struct Launch {   // the one the splash is up for
    std::shared_ptr<const std::vector<App>> apps;
    const App* app = nullptr;      // one of them
    std::vector<HWND> before;      // the windows from before it
    HWND front = nullptr;          // another program's window that kept the foreground as the splash opened, if any
    HWND window = nullptr;         // the app's, at the last look
    HWND came = nullptr;           // the app's window that had the foreground last
    bool charmsLost = false;       // CharmsLostForeground: the next look decides
    int takenBack = 0;             // how often the charms took the foreground back
    ULONGLONG startMs = 0;
    bool switched = false;         // the app was open already, and its window was brought forward
    bool opens = false;            // something opens in the app: maybe in a window it had already
    bool maximize = false;         // a snapped window of the app's that comes to the front is still to be maximized: once
    HWND growing = nullptr;        // the window that Windows was asked to maximize, until it is
    HMONITOR monitor = nullptr;    // the splash's: the app opens there
    std::vector<HWND> moved;       // the app's windows that Windows was asked to move there
    HWND coming = nullptr;         // the last of them, until it is there
    bool flipped = false, failed = false;   // failed: Windows couldn't start the app, or refused to switch to it
    ui::Monitor mon;
    wuc::ContainerVisual picture{nullptr};   // where the picture of an open app's window goes, on the card's back
    std::optional<UINT32> press;   // the pointer whose release dismisses the splash
    LaunchWait wait;
} g_launch;

// The card: the tile's face in front, the splash on its back. It turns half round its vertical axis as it grows from the
// tile's place to the whole monitor. The plain colour changes shape on the way; the tile's face and the icon lie on it,
// centred, at even scales. Returns the place on its back for the picture of an open app's window, over the icon: around
// (0, 0) too, and the size of the monitor in the end. That one changes shape with the colour, so none of it shows around
// the picture of a window that fills the monitor. The front has a colour of its own if `face` is another app's.
wuc::ContainerVisual Flip(const wuc::ContainerVisual& root, const ui::Monitor& mon, D2D1_RECT_F tile,
                          const wuc::SpriteVisual& face, const std::shared_ptr<const Pixels>& icon, uint32_t color,
                          uint32_t faceColor) {
    const wuc::Compositor c = ui::Compositor();
    const float w = tile.right - tile.left, h = tile.bottom - tile.top;
    const auto curve = c.CreateCubicBezierEasingFunction({motion::kFlipX1, motion::kFlipY1}, {motion::kFlipX2, motion::kFlipY2});
    const auto animate = [&](const wuc::Visual& v, const wchar_t* channel, float from, float to) {
        ui::Animate(v, channel, from, to, 0, motion::kFlipMs, false, curve);
    };

    const wuc::ContainerVisual centre = c.CreateContainerVisual();   // the card's centre: what's inside is around (0, 0)
    auto perspective = winrt::Windows::Foundation::Numerics::float4x4::identity();
    perspective.m34 = -1 / (look::kFlipDepth * mon.w);
    centre.TransformMatrix(perspective);
    const float x = (tile.left + tile.right) / 2, y = (tile.top + tile.bottom) / 2;
    centre.Offset({x, y, 0});   // a first frame drawn before the animations start shows the tile in its place
    animate(centre, L"Offset.X", x, mon.w / 2);
    animate(centre, L"Offset.Y", y, mon.h / 2);
    root.Children().InsertAtTop(centre);

    const wuc::ContainerVisual card = c.CreateContainerVisual();
    card.RotationAxis({0, 1, 0});
    animate(card, L"RotationAngleInDegrees", 0, 180);
    centre.Children().InsertAtTop(card);

    const auto plate = [&](uint32_t rgb) {
        const wuc::SpriteVisual v = ui::Fill(w, h, 0xFF000000 | rgb);
        v.AnchorPoint({0.5f, 0.5f});
        animate(v, L"Size.X", w, mon.w);
        animate(v, L"Size.Y", h, mon.h);
        card.Children().InsertAtTop(v);
        return v;
    };
    plate(color);   // both sides
    if (faceColor != color) plate(faceColor).BackfaceVisibility(wuc::CompositionBackfaceVisibility::Hidden);

    const wuc::SpriteVisual front = c.CreateSpriteVisual();
    front.Brush(face.Brush());
    front.Size(face.Size());
    front.AnchorPoint({0.5f, 0.5f});
    front.BackfaceVisibility(wuc::CompositionBackfaceVisibility::Hidden);
    const float grown = std::min(mon.w / w, mon.h / h);
    animate(front, L"Scale.X", 1, grown);
    animate(front, L"Scale.Y", 1, grown);
    card.Children().InsertAtTop(front);

    const auto back = [&](float fromX, float fromY) {   // turned round, so it reads the right way in the end
        const wuc::ContainerVisual v = c.CreateContainerVisual();
        v.RotationAxis({0, 1, 0});
        v.RotationAngleInDegrees(180);
        v.BackfaceVisibility(wuc::CompositionBackfaceVisibility::Hidden);
        animate(v, L"Scale.X", fromX, 1);
        animate(v, L"Scale.Y", fromY, 1);
        card.Children().InsertAtTop(v);
        return v;
    };
    const float size = ui::Snap(look::kSplashIcon, mon.scale);
    const wuc::SpriteVisual sprite = ui::Sprite(size, size, mon.scale, [&](ID2D1DeviceContext* dc) {
        if (icon) ui::Bitmap(dc, *icon, {0, 0, size, size});
    });
    // whole pixels on the monitor in the end, so the icon is sharp
    sprite.Offset({ui::Snap((mon.w - size) / 2, mon.scale) - mon.w / 2, ui::Snap((mon.h - size) / 2, mon.scale) - mon.h / 2, 0});
    const float icons = std::min(1.0f, std::min(w, h) / 2 / size);   // from about the icon's part of the tile
    back(icons, icons).Children().InsertAtTop(sprite);
    return back(w / mon.w, h / mon.h);   // the plate's shape in every frame: a little stretched at first, exact in the end
}

// Lays the picture of the open app's window where the window is on the monitor, pixel for pixel once the flip ends.
void ShowPicture(const WindowPicture& taken) {
    const Launch& l = g_launch;
    if (l.flipped) {
        Log("splash: the window's picture came after the flip");
        return;
    }
    const float w = float(taken.pixels.w) / l.mon.scale, h = float(taken.pixels.h) / l.mon.scale;
    const wuc::SpriteVisual sprite = ui::Sprite(w, h, l.mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::Bitmap(dc, taken.pixels, {0, 0, w, h});
    });
    sprite.Offset({float(taken.at.x) / l.mon.scale - l.mon.w / 2, float(taken.at.y) / l.mon.scale - l.mon.h / 2, 0});
    if (GetTickCount64() - l.startMs >= motion::kFlipEdgeMs) {   // the back shows already
        sprite.Opacity(0);
        ui::Fade(sprite, 1, motion::kPictureFadeMs);
    }
    l.picture.Children().InsertAtTop(sprite);
}

void Covered() {
    if (g_covered) std::exchange(g_covered, nullptr)();
}

void DecideCharms(const LaunchSight& sight) {
    Launch& l = g_launch;
    if (!CharmsShowing()) l.charmsLost = false;   // closed meanwhile: it isn't about the next bar or pane
    if (!l.charmsLost) return;
    const bool ours = ui::IsOurs(GetForegroundWindow());   // back already, or a tap on the splash closed them
    if (!ours && !sight.inFront && !sight.other) return;   // nobody has it, or a window that isn't on screen yet: the next look
    l.charmsLost = false;
    if (ours) return;
    if (sight.inFront && l.takenBack < kTakeBacks && CharmsTakeForeground()) {
        ++l.takenBack;
        Log("splash: the charms took the foreground back from the app");
    } else {
        CloseCharms(true);
    }
}

// The app opens on the splash's monitor, wherever its window was or Windows put it. Once for each: one that goes back may.
bool Bring(HWND w) {
    Launch& l = g_launch;
    if (!w || std::find(l.moved.begin(), l.moved.end(), w) != l.moved.end() || !MoveTo(w, l.monitor)) return false;
    l.moved.push_back(w);
    l.coming = w;
    return true;
}

void Look() {
    Launch& l = g_launch;
    const LaunchSight sight = LookForApp(*l.app, *l.apps, l.before, l.came);
    l.window = sight.window;
    if (sight.inFront) l.came = sight.inFront;
    if (l.window) std::erase(l.before, l.window);   // an old one that came forward still counts once another of the app's does
    DecideCharms(sight);
    if (Bring(l.window)) Log("splash: %ls opened on another monitor: it comes to this one", l.app->name.c_str());
    if (!IsWindow(l.coming) || MonitorFromWindow(l.coming, MONITOR_DEFAULTTONEAREST) == l.monitor) l.coming = nullptr;
    if (l.maximize && sight.inFront && IsWindowArranged(sight.inFront) && !IsZoomed(sight.inFront)) {   // its old one, or one that came back where it was
        l.maximize = false;   // the user may snap it again
        if (MaximizeAnyway(sight.inFront)) l.growing = sight.inFront;
    }
    if (!IsWindow(l.growing) || (IsZoomed(l.growing) && l.growing != l.coming)) l.growing = nullptr;   // until then the splash stays: a snapped window counts as settled too
    // A window switched to only has to be in front, also if the charms took over since. It can have the foreground while
    // it is still minimized. Until then it doesn't count as settled: a slow app's isn't raised yet.
    const LaunchLook look{.flipped = l.flipped,
                          .failed = l.failed,
                          .other = sight.other && sight.other != l.front,
                          .window = sight.window != nullptr,
                          .settled = sight.settled && !l.switched && !l.growing && !l.coming,
                          .front = l.switched && l.came && !IsIconic(l.came) && !l.growing && !l.coming};
    const ULONGLONG ms = GetTickCount64() - l.startMs;
    if (l.wait.Look(ms, look) == LaunchAnswer::Wait) return;
    Log("splash: %ls after %llu ms, window=%d settled=%d front=%d other=%d failed=%d", l.app->name.c_str(), ms, look.window,
        look.settled, look.front, look.other, look.failed);
    CloseSplash(true);
}

void Hide() {
    g_fading = false;
    ++g_generation;   // a fade's completion that comes later does nothing
    KillTimer(g_layer->Hwnd(), kHideTimer);
    g_layer->Hide();
    g_layer->Root().Children().RemoveAll();
}

bool RefuseActivation(UINT msg, LRESULT& result) {   // so a tap doesn't take the foreground from the app
    if (msg == WM_POINTERACTIVATE) result = PA_NOACTIVATE;
    else if (msg == WM_MOUSEACTIVATE) result = MA_NOACTIVATE;
    else return false;
    return true;
}

bool FadingMessage(UINT msg, WPARAM wp, LRESULT& result) {
    if (msg != WM_TIMER || wp != kHideTimer) return RefuseActivation(msg, result);
    Hide();
    return true;
}

bool SplashMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {   // losing the foreground is normal: the app comes forward under it
    if (msg == kWindowPictureMessage) {
        const WindowPicture taken = TakenPicture(wp);   // also for a splash that has gone: then the pixels go here
        if (g_open && wp == g_generation && !taken.pixels.Empty()) ShowPicture(taken);
        return true;
    }
    if (g_fading) return FadingMessage(msg, wp, result);
    if (!g_open) return false;
    // The second tap of a double-tap on an open app's tile, or on a menu's item. Not if a window of ours has the foreground: a
    // press takes it from the charms as it closes them.
    const bool open = g_launch.switched || g_launch.opens;
    if (open && !g_launch.flipped && !ui::IsOurs(GetForegroundWindow()) && RefuseActivation(msg, result)) return true;
    switch (msg) {
    case WM_TIMER:
        if (wp != kLookTimer) return false;
        Look();
        return true;
    case kLaunchFailedMessage:
        if (wp != g_generation) return true;
        g_launch.failed = true;
        Look();
        return true;
    case WM_POINTERDOWN: {
        const bool charms = CharmsShowing();
        CloseCharms(true);   // a press outside them closes only them (as on Start)
        g_launch.press.reset();
        // Not on the flip: it could be the second tap of a double-tap on the tile.
        if (g_launch.flipped && !charms && IS_POINTER_FIRSTBUTTON_WPARAM(wp)) g_launch.press = GET_POINTERID_WPARAM(wp);
        return true;
    }
    case WM_POINTERUP:   // a tap or click
        if (g_launch.press != UINT32(GET_POINTERID_WPARAM(wp)) || IS_POINTER_CANCELED_WPARAM(wp)) return true;
        break;
    case WM_KEYDOWN:
        if (wp != VK_ESCAPE) return false;
        break;
    default:
        return false;
    }
    Log("splash: dismissed");
    CloseSplash(false);
    return true;
}
}   // namespace

void OpenSplash(HMONITOR m, const App& app, std::shared_ptr<const std::vector<App>> apps, HWND window, D2D1_RECT_F tile,
                const wuc::SpriteVisual& face, std::function<void()> covered,
                const std::function<void(HWND splash, WPARAM launch)>& open, uint32_t faceColor, bool maximize) {
    CloseSplash(false);   // the last launch's
    CloseAttention();     // it would lie over it
    if (!g_layer) g_layer = std::make_unique<ui::Layer>(0, SplashMessage);
    const unsigned generation = ++g_generation;
    g_covered = std::move(covered);
    g_launch.apps = std::move(apps);   // the rest is as CloseSplash left it: empty
    g_launch.app = &app;
    g_launch.monitor = m;
    g_launch.before = WindowsOnScreen();
    const ui::Monitor mon = g_launch.mon = ui::MonitorOf(m, ui::StartScale());
    const wuc::ContainerVisual root = g_layer->Root();
    root.Children().RemoveAll();
    ui::JumpOpacity(root, 1);
    g_layer->Place(m, {0, 0, mon.w, mon.h}, ui::StartScale());
    const bool came = window && open;
    bool maximizing = false, comes = false;
    if (window && !came) {   // before SwitchTo restores it
        const bool was = IsZoomed(window) != FALSE;
        comes = Bring(window);   // a maximized one is so again there
        maximizing = maximize && MaximizeAnyway(window);
        if (maximizing || (was && comes)) g_launch.growing = window;
        TakePicture(window, g_layer->Hwnd(), generation, was ? comes : maximizing);
    }
    g_launch.maximize = maximize && !maximizing;
    const uint32_t color = app.tileColor ? app.tileColor : CurrentSettings().startAccent;
    ui::Then([&] { g_launch.picture = Flip(root, mon, tile, face, app.icon, color, open ? faceColor : color); },
             [generation] {
                 if (generation != g_generation) return;
                 g_launch.flipped = true;
                 Covered();
             });
    if (!g_layer->Show(!came)) {   // the keyboard for Esc, and the right to let the app come forward
        g_launch.front = GetForegroundWindow();
        Log("splash: Windows refused it the keyboard");
    }
    ui::SetForegroundHome(g_layer->Hwnd());   // the charms over it give the foreground back to it
    RaiseEdges();
    g_open = true;
    g_launch.startMs = GetTickCount64();
    SetTimer(g_layer->Hwnd(), kLookTimer, kLookMs, nullptr);
    if (open) {   // the user didn't open `app` itself: it stays new
        g_launch.opens = true;
        if (came) {
            std::erase(g_launch.before, window);
            g_launch.window = g_launch.came = window;
        }
        open(g_layer->Hwnd(), generation);
        return;
    }
    NoteAppOpened(app.id);
    const Switched switched = window ? SwitchTo(window, app.name, !maximizing && !comes) : Switched::No;
    if (switched == Switched::No) {
        ShellOpen(L"shell:AppsFolder\\" + app.id, app.name, g_layer->Hwnd(), generation);
        return;
    }
    std::erase(g_launch.before, window);   // it counts as the app's from the start
    g_launch.window = window;
    g_launch.switched = true;
    g_launch.failed = switched == Switched::Refused;   // the splash goes once the flip has finished
}

void CloseSplash(bool animate) {
    if (!g_open) {
        if (g_fading && !animate) Hide();
        return;
    }
    g_open = false;
    KillTimer(g_layer->Hwnd(), kLookTimer);
    Covered();
    if (!StartOpen()) ui::SetForegroundHome(nullptr);   // open, Start has taken over as the home already
    if (IsWindow(g_launch.window)) ui::SetPreviousForeground(g_launch.window);   // also for the bar or pane, when they close later
    if (GetForegroundWindow() == g_layer->Hwnd()) ui::RestoreForeground();
    if (g_launch.charmsLost && !ui::IsOurs(GetForegroundWindow())) CloseCharms(animate);   // no look decided: as without a splash
    g_launch = {};
    if (!animate) {
        Hide();
        return;
    }
    g_fading = true;
    SetTimer(g_layer->Hwnd(), kHideTimer, kHideMs, nullptr);
    ui::Then([] { ui::Fade(g_layer->Root(), 0, motion::kSplashFadeMs); },
             [generation = ++g_generation] {
                 if (generation == g_generation) Hide();
             });
}

bool SplashOpen() { return g_open; }

void CharmsLostForeground() {
    if (g_open) g_launch.charmsLost = true;
    else CloseCharms(true);
}
