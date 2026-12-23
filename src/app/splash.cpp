#include "splash.h"
#include <winrt/Windows.Foundation.Numerics.h>
#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include "app.h"
#include "charms.h"
#include "edges.h"
#include "files.h"
#include "launch.h"
#include "launch_wait.h"
#include "look.h"
#include "motion.h"
#include "start.h"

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
    bool flipped = false, failed = false;
    std::optional<UINT32> press;   // the pointer whose release dismisses the splash
    LaunchWait wait;
} g_launch;

// The card: the tile's face in front, the splash on its back. It turns half round its vertical axis as it grows from the
// tile's place to the whole monitor. Only the plain colour changes shape; both faces lie on it, centred, at even scales.
void Flip(const wuc::ContainerVisual& root, const ui::Monitor& mon, D2D1_RECT_F tile, const wuc::SpriteVisual& face,
          const Pixels& icon, uint32_t color) {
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

    const wuc::SpriteVisual plate = ui::Fill(w, h, 0xFF000000 | color);   // both sides
    plate.AnchorPoint({0.5f, 0.5f});
    animate(plate, L"Size.X", w, mon.w);
    animate(plate, L"Size.Y", h, mon.h);
    card.Children().InsertAtTop(plate);

    const wuc::SpriteVisual front = c.CreateSpriteVisual();
    front.Brush(face.Brush());
    front.Size(face.Size());
    front.AnchorPoint({0.5f, 0.5f});
    front.BackfaceVisibility(wuc::CompositionBackfaceVisibility::Hidden);
    const float grown = std::min(mon.w / w, mon.h / h);
    animate(front, L"Scale.X", 1, grown);
    animate(front, L"Scale.Y", 1, grown);
    card.Children().InsertAtTop(front);

    const wuc::ContainerVisual back = c.CreateContainerVisual();   // turned round, so it reads the right way in the end
    back.RotationAxis({0, 1, 0});
    back.RotationAngleInDegrees(180);
    back.BackfaceVisibility(wuc::CompositionBackfaceVisibility::Hidden);
    const float size = ui::Snap(look::kSplashIcon, mon.scale);
    const float from = std::min(1.0f, std::min(w, h) / 2 / size);   // about the icon's part of the tile
    animate(back, L"Scale.X", from, 1);
    animate(back, L"Scale.Y", from, 1);
    const wuc::SpriteVisual picture = ui::Sprite(size, size, mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::Bitmap(dc, icon, {0, 0, size, size});
    });
    // whole pixels on the monitor in the end, so the icon is sharp
    picture.Offset({ui::Snap((mon.w - size) / 2, mon.scale) - mon.w / 2, ui::Snap((mon.h - size) / 2, mon.scale) - mon.h / 2, 0});
    back.Children().InsertAtTop(picture);
    card.Children().InsertAtTop(back);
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

void Look() {
    Launch& l = g_launch;
    const LaunchSight sight = LookForApp(*l.app, *l.apps, l.before, l.came);
    l.window = sight.window;
    if (sight.inFront) l.came = sight.inFront;
    if (l.window) std::erase(l.before, l.window);   // an old one that came forward still counts once another of the app's does
    DecideCharms(sight);
    const LaunchLook look{.flipped = l.flipped,
                          .failed = l.failed,
                          .other = sight.other && sight.other != l.front,
                          .window = sight.window != nullptr,
                          .settled = sight.settled};
    const ULONGLONG ms = GetTickCount64() - l.startMs;
    if (l.wait.Look(ms, look) == LaunchAnswer::Wait) return;
    Log("splash: %ls after %llu ms, window=%d settled=%d other=%d failed=%d", l.app->name.c_str(), ms, look.window,
        look.settled, look.other, look.failed);
    CloseSplash(true);
}

void Hide() {
    g_fading = false;
    ++g_generation;   // a fade's completion that comes later does nothing
    KillTimer(g_layer->Hwnd(), kHideTimer);
    g_layer->Hide();
    g_layer->Root().Children().RemoveAll();
}

bool FadingMessage(UINT msg, WPARAM wp, LRESULT& result) {
    if (msg == WM_TIMER && wp == kHideTimer) Hide();
    else if (msg == WM_POINTERACTIVATE) result = PA_NOACTIVATE;   // a tap doesn't take the foreground from the app
    else if (msg == WM_MOUSEACTIVATE) result = MA_NOACTIVATE;
    else return false;
    return true;
}

bool SplashMessage(UINT msg, WPARAM wp, LPARAM, LRESULT& result) {   // losing the foreground is normal: the app comes forward under it
    if (g_fading) return FadingMessage(msg, wp, result);
    if (!g_open) return false;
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

void OpenSplash(HMONITOR m, const App& app, std::shared_ptr<const std::vector<App>> apps, D2D1_RECT_F tile,
                const wuc::SpriteVisual& face, std::function<void()> covered) {
    CloseSplash(false);   // the last launch's
    if (!g_layer) g_layer = std::make_unique<ui::Layer>(0, SplashMessage);
    const unsigned generation = ++g_generation;
    g_covered = std::move(covered);
    g_launch.apps = std::move(apps);   // the rest is as CloseSplash left it: empty
    g_launch.app = &app;
    g_launch.before = WindowsOnScreen();
    const ui::Monitor mon = ui::MonitorOf(m, ui::StartScale());
    const wuc::ContainerVisual root = g_layer->Root();
    root.Children().RemoveAll();
    ui::JumpOpacity(root, 1);
    g_layer->Place(m, {0, 0, mon.w, mon.h}, ui::StartScale());
    ui::Then([&] { Flip(root, mon, tile, face, app.icon, app.tileColor ? app.tileColor : CurrentSettings().startAccent); },
             [generation] {
                 if (generation != g_generation) return;
                 g_launch.flipped = true;
                 Covered();
             });
    if (!g_layer->Show(true)) {   // the keyboard for Esc, and the right to let the app come forward
        g_launch.front = GetForegroundWindow();
        Log("splash: Windows refused it the keyboard");
    }
    ui::SetForegroundHome(g_layer->Hwnd());   // the charms over it give the foreground back to it
    RaiseEdges();
    g_open = true;
    g_launch.startMs = GetTickCount64();
    SetTimer(g_layer->Hwnd(), kLookTimer, kLookMs, nullptr);
    ShellOpen(L"shell:AppsFolder\\" + app.id, app.name, g_layer->Hwnd(), generation);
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

void CharmsLostForeground() {
    if (g_open) g_launch.charmsLost = true;
    else CloseCharms(true);
}
