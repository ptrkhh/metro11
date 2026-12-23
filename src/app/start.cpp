#include "start.h"
#include <windowsx.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include "account.h"
#include "actions.h"
#include "apps.h"
#include "charms.h"
#include "corners.h"
#include "edges.h"
#include "files.h"
#include "launch.h"
#include "look.h"
#include "menu.h"
#include "motion.h"
#include "name_box.h"
#include "pan_velocity.h"
#include "pane.h"
#include "splash.h"
#include "start_background.h"
#include "start_edit.h"
#include "start_layout.h"
#include "start_view.h"
#include "start_zoom.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

HWND g_app = nullptr;
bool g_firstRun = false;
bool g_iconsDue = false;     // an import's icons, asked for while an older refresh may have been running
bool g_open = false, g_active = false;
unsigned g_generation = 0;   // so an old close animation can't hide a newer opening

constexpr float kTapSlop = 8;               // a press that moved less is a tap or a hold; more is a pan [C]
constexpr UINT_PTR kHoldTimer = 1;          // on Start's window, while a finger or pen may become a hold
constexpr UINT kHoldMs = 500;               // down this long on a tile, a group or a group's name: its menu
constexpr float kMouseSlop = 4;             // the mouse drags a tile or group once it has moved this far [C]
constexpr UINT_PTR kDragTimer = 2;          // while a tile or group is dragged
constexpr UINT kDragTickMs = 30;            // how often a resting pointer looks for its tile's or group's place
constexpr float kWheelVelocity = 900;       // DIP/s per mouse-wheel notch: about 300 DIP of travel [C]
constexpr float kTouchpadDip = 0.6f;        // DIP per wheel unit for a precision touchpad's fine steps [C]

struct PressState {                         // the one pointer down on Start
    bool down = false;
    UINT32 id = 0;
    D2D1_POINT_2F at{};                     // where it went down, Start DIPs
    float startPosition = 0;                // the tracker's position then
    bool panning = false;
    int tile = -1;                          // the pressed tile, or -1; -2 - i: the button i (Buttons())
    bool right = false;                     // made with the right mouse button (or the pen's): for a menu
    bool held = false;                      // it opened or closed a menu or the name box, or lifted its tile or group: letting go does nothing
    int group = -1;                         // the pressed group: zoomed out all of it, else by its name's line. Or -1
} g_press;
struct PinchState {                         // a second finger down: with g_press's, whose `at` is then where it is now
    bool on = false;
    UINT32 id = 0;
    D2D1_POINT_2F at{};                     // where it is now
} g_pinch;
PanVelocity g_velocity;
int g_focus = -1;                                // the keyboard's tile, or -1
wuc::SpriteVisual g_frame{nullptr};              // its frame, inside the tile's visual: it slides along

void ShowFocus(bool scroll = true) {
    if (g_frame) g_frame.Parent().Children().Remove(g_frame);
    g_frame = nullptr;
    if (g_focus < 0 || size_t(g_focus) >= TileViews().size()) return;
    const TileView& tile = TileViews()[size_t(g_focus)];
    const D2D1_RECT_F r = tile.rect;
    const float w = r.right - r.left + 8, h = r.bottom - r.top + 8;
    g_frame = ui::Sprite(w, h, StartMon().scale, [w, h](ID2D1DeviceContext* dc) {   // 2 DIP, 2 DIP outside the tile
        ui::FillRect(dc, {0, 0, w, 2}, look::kText);
        ui::FillRect(dc, {0, h - 2, w, h}, look::kText);
        ui::FillRect(dc, {0, 0, 2, h}, look::kText);
        ui::FillRect(dc, {w - 2, 0, w, h}, look::kText);
    });
    g_frame.Offset({ui::Snap(-4, StartMon().scale), ui::Snap(-4, StartMon().scale), 0});
    tile.visual.Children().InsertAtTop(g_frame);
    if (!scroll) return;
    // scroll it into view, keeping the page margin
    if (r.left - ScrollPosition() < look::kStartLeft) ScrollTo(r.left - look::kStartLeft);
    else if (r.right - ScrollPosition() > StartMon().w - look::kStartLeft)
        ScrollTo(r.right - (StartMon().w - look::kStartLeft));
}

void DropFocus() {
    if (g_focus < 0) return;
    g_focus = -1;
    ShowFocus();
}

void MoveFocus(WPARAM key) {   // to the nearest tile that way: distance along it, plus twice the distance across
    if (TileViews().empty()) return;
    if (g_focus < 0) {
        g_focus = 0;
        ShowFocus();
        return;
    }
    const auto centre = [](const D2D1_RECT_F& r) { return D2D1_POINT_2F{(r.left + r.right) / 2, (r.top + r.bottom) / 2}; };
    const D2D1_RECT_F current = TileViews()[size_t(g_focus)].rect;
    const D2D1_POINT_2F from = centre(current);
    int best = -1;
    float bestScore = 0;
    for (size_t i = 0; i < TileViews().size(); ++i) {
        const D2D1_POINT_2F c = centre(TileViews()[i].rect);
        const D2D1_RECT_F& r = TileViews()[i].rect;
        const bool past = key == VK_RIGHT  ? r.left >= current.right
                          : key == VK_LEFT ? r.right <= current.left
                          : key == VK_DOWN ? r.top >= current.bottom
                                           : r.bottom <= current.top;
        if (!past) continue;   // wholly that way, so Left never lands on a tile below
        const float dx = c.x - from.x, dy = c.y - from.y;
        const float along = key == VK_RIGHT ? dx : key == VK_LEFT ? -dx : key == VK_DOWN ? dy : -dy;
        const float across = key == VK_RIGHT || key == VK_LEFT ? std::abs(dy) : std::abs(dx);
        const float score = along + 2 * across;
        if (best < 0 || score < bestScore) best = int(i), bestScore = score;
    }
    if (best >= 0) g_focus = best;
    ShowFocus();
}

bool StartMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);

std::vector<std::wstring> PinnedIds() {
    std::vector<std::wstring> ids;
    for (const TileGroup& g : Layout().groups)
        for (const Tile& t : g.tiles)
            if (t.app != kDesktopTile) ids.push_back(t.app);
    return ids;
}

void Unpress() {
    EndDrag();   // a tile or group still lifted goes back
    KillTimer(StartLayer()->Hwnd(), kDragTimer);
    KillTimer(StartLayer()->Hwnd(), kHoldTimer);
    if (g_press.tile >= 0 && size_t(g_press.tile) < TileViews().size()) ui::Press(TileViews()[size_t(g_press.tile)].visual, false);
    else if (g_press.tile <= -2) ui::Press(Buttons()[size_t(-2 - g_press.tile)].visual, false);
    g_press = {};
    g_pinch = {};   // the picture stays as the fingers left it: Start closes, or the caller moves it on
}

// What every way out of the normal view ends first: the button, the wheel and the keys (Zoom), and a pinch.
void LeaveTiles() {
    Unpress();
    CloseMenu(true);   // its tile moves away
    SaveNameBox();   // so does its group (Ctrl + wheel, under the box): as a tap elsewhere
    DropFocus();   // Enter must not start a tile there
}

void Zoom(bool out, int group = -1) {   // in: to that group, or to where Start was scrolled before
    if (out == ZoomedOut() && !g_pinch.on) return;   // there already, or on its way
    LeaveTiles();
    if (out) ZoomStartOut();
    else ZoomStartIn(group);
}

void FinishPinch(UINT32 lifted) {   // the view settles; the other finger does nothing until it lifts too
    const UINT32 other = lifted == g_press.id ? g_pinch.id : g_press.id;
    EndPinch();
    Unpress();
    g_press.down = g_press.held = true;
    g_press.id = other;
}

// What every closing changes at once. What moves is the caller's; so is running the result, which hides the layer
// unless Start has opened again.
std::function<void()> Leave(bool animate) {
    ResetStartCorner();
    g_open = false;
    g_active = false;
    Unpress();
    CloseMenu(animate);
    CloseNameBox();   // nothing is saved
    ui::SetForegroundHome(nullptr);
    return [generation = ++g_generation] {
        if (generation == g_generation) StartLayer()->Hide();
    };
}

void InvokeTile(int i) {
    if (i < 0 || size_t(i) >= TileViews().size()) return;
    const TileView tile = TileViews()[size_t(i)];
    const HMONITOR m = StartMonitor();
    const auto apps = Apps();
    const App* app = tile.app == kDesktopTile ? nullptr : FindApp(*apps, tile.app);
    if (app) {   // it starts, or its window comes forward: its tile becomes its splash
        const bool newWindow = Layout().groups[tile.ref.group].tiles[tile.ref.tile].newWindow;
        const HWND window = newWindow ? nullptr : FindAppWindow(*app, *apps);
        const auto hide = Leave(true);
        ExitTiles();
        tile.visual.IsVisible(false);   // the splash's card takes its place
        const float scrolled = ui::Snap(ScrollPosition(), StartMon().scale);
        OpenSplash(m, *app, apps, window,
                   {tile.rect.left - scrolled, tile.rect.top, tile.rect.right - scrolled, tile.rect.bottom},
                   tile.visual, hide);   // Start's background stays until the card covers it
        return;
    }
    CloseStart(true);
    if (tile.app == kDesktopTile) Do(Action::Desktop, m);
    else Log("start: %ls isn't installed any more", tile.app.c_str());
}

bool OnItsPlace(const PressState& press, D2D1_POINT_2F p) {   // the pressed tile or group is still the one at p
    return press.tile >= 0 ? TileAt(p) == press.tile : press.group >= 0 && GroupAt(p) == press.group;
}

void OpenItsMenu(const PressState& press) { press.tile >= 0 ? OpenTileMenu(press.tile, false) : OpenGroupMenu(press.group); }

bool CanLift() { return g_press.tile >= 0 || (g_press.group >= 0 && ZoomedOut()); }   // not a group by its name in the normal view

void OnHold() {   // a finger or pen has been down for kHoldMs, maybe
    KillTimer(StartLayer()->Hwnd(), kHoldTimer);
    if (!g_press.down || g_press.held || g_press.panning || (g_press.tile < 0 && g_press.group < 0)) return;
    // No menu if the bar or a pane came up over it meanwhile, or the finger isn't on its tile or group any more. The press
    // ends then: this late, lifting never launches.
    POINTER_INFO pi{};
    const bool down = GetPointerInfo(g_press.id, &pi) && (pi.pointerFlags & POINTER_FLAG_INCONTACT);
    const D2D1_POINT_2F p = StartLayer()->ToDip(pi.ptPixelLocation);
    if (CharmsShowing() || !down || std::hypot(p.x - g_press.at.x, p.y - g_press.at.y) >= kTapSlop || !OnItsPlace(g_press, p)) {
        Unpress();
        return;
    }
    if (g_press.tile >= 0) ui::Press(TileViews()[size_t(g_press.tile)].visual, false);
    g_press.held = true;
    g_press.at = p;   // a drag counts from here
    OpenItsMenu(g_press);
}

void Lift(D2D1_POINT_2F p) {   // the pressed tile or group comes along with the pointer from here on
    const int tile = std::exchange(g_press.tile, -1), group = std::exchange(g_press.group, -1);
    g_press.held = true;   // also when the drag ends before the press does (Esc, a rebuild)
    if (tile >= 0) BeginDrag(tile, g_press.at, p);
    else BeginGroupDrag(group, g_press.at, p);
    SetTimer(StartLayer()->Hwnd(), kDragTimer, kDragTickMs, nullptr);
}

void OnDragTimer() {
    if (!Dragging()) {
        KillTimer(StartLayer()->Hwnd(), kDragTimer);
        return;
    }
    POINTER_INFO pi{};
    const bool gone = GetPointerInfo(g_press.id, &pi) ? !(pi.pointerFlags & POINTER_FLAG_INCONTACT)
                                                      : GetLastError() == ERROR_INVALID_PARAMETER;   // no such pointer any more
    if (gone) Unpress();   // its release never came
    else DragTick();
}

// A second finger, at `p`, while the one of g_press, now at `first`, is down: a press, a hold or a pan becomes a pinch.
void OnSecondFinger(UINT32 id, D2D1_POINT_2F p, D2D1_POINT_2F first) {
    if (g_pinch.on || Dragging()) return;   // a third one; or a tile or group is on its way
    if (g_press.held && g_press.tile < 0 && g_press.group < 0) return;   // that press is over: it was a pinch or a drag
    if (g_press.tile <= -2 || ButtonAt(p) >= 0) return;
    const UINT32 one = g_press.id;
    LeaveTiles();   // also the menu of a hold
    g_press.down = true;
    g_press.id = one;
    g_press.at = first;
    g_pinch = {true, id, p};
    BeginPinch(first, p);
}

bool OnPointer(UINT msg, WPARAM wp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const D2D1_POINT_2F p = info ? StartLayer()->ToDip(pi.ptPixelLocation) : D2D1_POINT_2F{};
    const bool finger = pi.pointerType == PT_TOUCH || pi.pointerType == PT_PEN;
    if (g_pinch.on && msg != WM_POINTERDOWN && (id == g_press.id || id == g_pinch.id)) {
        if (info && msg != WM_POINTERCAPTURECHANGED && !IS_POINTER_CANCELED_WPARAM(wp)) {
            (id == g_press.id ? g_press.at : g_pinch.at) = p;
            PinchTo(g_press.at, g_pinch.at);
        }
        if (msg != WM_POINTERUPDATE || (info && !(pi.pointerFlags & POINTER_FLAG_INCONTACT))) FinishPinch(id);
        return true;
    }
    switch (msg) {
    case WM_POINTERDOWN: {
        CloseCharms(true);   // a press outside the bar, pane or menu closes it (spec 9.4); Start is ours, so they don't see it themselves
        if (SaveNameBox()) {   // a press beside the name box only closes it: what lies there does nothing
            if (!g_press.down) g_press.down = g_press.held = true, g_press.id = id;
            return true;
        }
        const bool right = !IS_POINTER_FIRSTBUTTON_WPARAM(wp);
        if (!info || (right && !IS_POINTER_SECONDBUTTON_WPARAM(wp))) return true;   // the middle button does nothing
        if (g_press.down) {   // a second finger; or the first one's release never came (the rule edges.cpp has)
            POINTER_INFO old{};
            if (id != g_press.id && GetPointerInfo(g_press.id, &old) && (old.pointerFlags & POINTER_FLAG_INCONTACT)) {
                if (pi.pointerType == PT_TOUCH && old.pointerType == PT_TOUCH) OnSecondFinger(id, p, StartLayer()->ToDip(old.ptPixelLocation));
                return true;
            }
            if (g_pinch.on) EndPinch();
            Unpress();
        }
        if (MenuClosedBy(StartLayer()->Hwnd())) {   // nor does one beside a menu of Start's do more than close that
            g_press.down = g_press.held = true;
            g_press.id = id;
            return true;
        }
        if (const int b = right ? -1 : ButtonAt(p); b >= 0) {
            g_press = {true, id, p, ScrollPosition(), false, -2 - b};
            ui::Press(Buttons()[size_t(b)].visual, true);
            return true;
        }
        // Nothing under it while the view is still on its way: the second tap of a double tap on a group would start an app.
        g_press = {true, id, p, ScrollPosition(), false, ZoomedOut() || ZoomMoving() ? -1 : TileAt(p), right};
        if (g_press.tile < 0 && !ZoomMoving()) g_press.group = GroupAt(p);
        DropFocus();   // the pointer takes over from the keyboard
        if (finger) {
            if (GetTickCount64() - ScrolledAt() < 100) g_press.tile = g_press.group = -1;   // still coasting: this touch only stops the tiles [C]
            ScrollTo(ScrollPosition());   // a finger going down stops the inertia [C]
            g_velocity.Reset();
            g_velocity.Add(p.x, pi.dwTime);
        }
        if (g_press.tile < 0 && g_press.group < 0) return true;
        if (g_press.tile >= 0) ui::Press(TileViews()[size_t(g_press.tile)].visual, true);
        if (finger && !right) SetTimer(StartLayer()->Hwnd(), kHoldTimer, kHoldMs, nullptr);
        return true;
    }
    case WM_POINTERUPDATE: {
        if (!g_press.down || id != g_press.id || !info) return false;
        // No release of its own will come: it never came, or the mouse's button was let go while another is held.
        if (!(pi.pointerFlags & POINTER_FLAG_INCONTACT) ||
            (!finger && !(g_press.right ? IS_POINTER_SECONDBUTTON_WPARAM(wp) : IS_POINTER_FIRSTBUTTON_WPARAM(wp)))) {
            Unpress();
            return true;
        }
        if (Dragging()) {
            DragTo(p);
            return true;
        }
        const float moved = std::hypot(p.x - g_press.at.x, p.y - g_press.at.y);
        if (g_press.held) {   // from the menu it opened on to a drag
            if (!CanLift() || moved < kTapSlop) return true;
            if (g_active || CharmsShowing() || NameBoxOpen()) {   // the open menu has the foreground: it has been used, or closed
                g_press.tile = g_press.group = -1;
                return true;
            }
            CloseMenu(true);
            Lift(p);
            return true;
        }
        if (!finger) {   // the mouse doesn't drag-scroll [C]
            if (CanLift() && !g_press.right && moved >= kMouseSlop) Lift(p);
            return true;
        }
        if (g_press.tile <= -2 || g_press.right) return true;   // nor does a press on a button, or for a menu
        g_velocity.Add(p.x, pi.dwTime);
        if (!g_press.panning && moved >= kTapSlop) {
            g_press.panning = true;
            g_press.at = p;   // pan from here, so the tiles don't jump by the slop
            KillTimer(StartLayer()->Hwnd(), kHoldTimer);
            if (g_press.tile >= 0) ui::Press(TileViews()[size_t(g_press.tile)].visual, false);
            g_press.tile = g_press.group = -1;
        }
        if (g_press.panning && !ZoomedOut()) ScrollTo(g_press.startPosition - (p.x - g_press.at.x));
        return true;
    }
    case WM_POINTERUP: {
        if (!g_press.down || id != g_press.id) return true;   // handled too, or Windows could make a right click of it
        if (Dragging() && info && !IS_POINTER_CANCELED_WPARAM(wp)) DropDragged(p);
        const PressState press = g_press;
        Unpress();
        if (IS_POINTER_CANCELED_WPARAM(wp) || press.held) return true;   // no tap, no fling; a hold's menu stays open
        if (press.right) {
            if (info && OnItsPlace(press, p)) OpenItsMenu(press);
            return true;
        }
        // A finger or pen can lift past the slop with no update having reported it.
        const bool moved = finger && std::hypot(p.x - press.at.x, p.y - press.at.y) >= kTapSlop;
        if (press.panning) {
            if (ZoomedOut()) return true;   // it doesn't scroll
            if (info) g_velocity.Add(p.x, pi.dwTime);   // a finger that stopped before lifting doesn't fling
            ScrollBy(-g_velocity.Velocity());   // the fling
        } else if (press.tile <= -2 && info && ButtonAt(p) == -2 - press.tile) {
            const auto invoke = Buttons()[size_t(-2 - press.tile)].invoke;   // a copy: invoking may rebuild Buttons()
            invoke();
        } else if (press.tile >= 0 && info && !moved && TileAt(p) == press.tile) {
            InvokeTile(press.tile);
        } else if (press.group >= 0 && ZoomedOut() && info && !moved && GroupAt(p) == press.group) {   // on a name: nothing
            Zoom(false, press.group);
        }
        return true;
    }
    case WM_POINTERCAPTURECHANGED:
        if (g_press.down && id == g_press.id) Unpress();
        return true;
    }
    return false;
}

void OnWheel(UINT msg, WPARAM wp, LPARAM lp) {   // WM_POINTERWHEEL / HWHEEL (and the WM_MOUSE* ones, in case)
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);
    const bool pointer = msg == WM_POINTERWHEEL || msg == WM_POINTERHWHEEL, upright = msg == WM_POINTERWHEEL || msg == WM_MOUSEWHEEL;
    // A touchpad's pinch comes as Ctrl + wheel, maybe only marked so, without the key being down.
    POINTER_INFO pi{};
    const bool marked = pointer ? GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi) && (pi.dwKeyStates & POINTER_MOD_CTRL)
                                : (GET_KEYSTATE_WPARAM(wp) & MK_CONTROL) != 0;
    if (upright && (marked || GetKeyState(VK_CONTROL) < 0)) {
        if (delta < 0) Zoom(true);
        else if (delta > 0) Zoom(false, GroupAt(StartLayer()->ToDip({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)})));
        return;
    }
    if (ZoomedOut() || g_pinch.on) return;
    CloseMenu(true);   // its tile or group moves away, as in LeaveTiles
    SaveNameBox();
    const float sign = upright ? -1.0f : 1.0f;   // wheel down, tilt right: right
    if (delta % WHEEL_DELTA == 0)
        ScrollBy(sign * float(delta / WHEEL_DELTA) * kWheelVelocity);
    else
        ScrollStep(sign * float(delta) * kTouchpadDip);   // a touchpad's fine steps
}

bool StartMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!StartLayer() || !g_open) return false;
    switch (msg) {
    case WM_KEYDOWN: {
        const bool repeat = (HIWORD(lp) & KF_REPEAT) != 0;   // maybe a key still held from the tile's menu: it does nothing more here
        if (Dragging()) {   // Esc ends just the drag; the other keys do nothing
            if (wp == VK_ESCAPE) EndDrag();
            return wp == VK_ESCAPE;
        }
        const bool zoomed = ZoomedOut() || g_pinch.on;
        if (wp == VK_ESCAPE && !repeat && zoomed) {
            Zoom(false);
            return true;
        }
        if (GetKeyState(VK_CONTROL) < 0 && (wp == VK_OEM_MINUS || wp == VK_SUBTRACT || wp == VK_OEM_PLUS || wp == VK_ADD)) {
            Zoom(wp == VK_OEM_MINUS || wp == VK_SUBTRACT);
            return true;
        }
        if (wp == VK_ESCAPE && !repeat) {   // back to the last app [C]
            CloseStart(true);
            ui::RestoreForeground();
            return true;
        }
        if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN) {
            if (!zoomed) MoveFocus(wp);
            return true;
        }
        if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0 && !repeat) {
            InvokeTile(g_focus);
            return true;
        }
        return false;
    }
    case WM_CONTEXTMENU:   // the Menu key or Shift+F10 (-1); a right click is handled in OnPointer
        if (lp == -1 && g_focus >= 0 && !Dragging()) OpenTileMenu(g_focus, true);
        return true;
    case WM_TIMER:
        if (wp == kHoldTimer) OnHold();
        else if (wp == kDragTimer) OnDragTimer();
        else return false;
        return true;
    case WM_ACTIVATE: {   // another app came forward (Alt+Tab, Windows' Start, a click on the taskbar): Start goes
        g_active = LOWORD(wp) != WA_INACTIVE;
        const HWND front = GetForegroundWindow();   // null while the foreground is on its way: StartForeground hears where to
        if (!g_active && !ui::IsOurs(reinterpret_cast<HWND>(lp)) && front && !IsInputWindow(front)) CloseStart(true);
        return false;
    }
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        return OnPointer(msg, wp);
    case WM_POINTERWHEEL:
    case WM_POINTERHWHEEL:
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL:
        if (!Dragging()) OnWheel(msg, wp, lp);
        return true;
    }
    return false;
}

void Build(HMONITOR m) {
    EndDrag();   // its tile's or group's visual goes
    if (g_pinch.on) FinishPinch(g_pinch.id);
    g_focus = -1;
    g_frame = nullptr;
    g_press.tile = g_press.group = -1;   // a press caught by a rebuild launches nothing; a pan carries on
    BuildView(m, StartMessage, [] { Zoom(true); });
}
}   // namespace

void WarmStart(HWND app) {
    g_app = app;
    WarmStartBackground(app);
    g_firstRun = !LoadStartLayout();
    RefreshApps(app, PinnedIds());
    LoadAccount(app);
}

bool ImportStartLayout(StartLayout layout) {
    if (!ReplaceLayout(std::move(layout))) return false;
    g_firstRun = false;   // its pins would replace the imported ones
    RefreshApps(g_app, PinnedIds());   // icons are only loaded for pinned apps
    g_iconsDue = true;   // that did nothing if a refresh was running: once more after it
    Log("start: a layout imported");
    return true;
}

void OnAppsChanged() {
    const auto apps = Apps();
    if (std::exchange(g_iconsDue, false)) RefreshApps(g_app, PinnedIds());
    if (g_firstRun && !apps->empty()) {
        std::vector<AppName> names;
        for (const App& a : *apps) names.push_back({a.id, a.name});
        Layout() = FirstRunLayout(names);
        g_firstRun = false;
        SaveStartLayout();
        Log("start: first run, %zu tiles pinned", Layout().groups[0].tiles.size());
        RefreshApps(g_app, PinnedIds());   // their icons
        return;
    }
    // Every opening asks for a fresh list, which arrives about a second later. Redraw only if a pinned tile changed, so
    // a press carries on.
    const auto same = [&](const std::wstring& id) {
        const App *was = FindApp(*DrawnApps(), id), *now = FindApp(*apps, id);
        if (!was || !now) return was == now;
        return was->name == now->name && was->tileColor == now->tileColor && was->icon.Empty() == now->icon.Empty();
    };
    const std::vector<std::wstring> ids = PinnedIds();
    if (g_open && !std::all_of(ids.begin(), ids.end(), same)) RedrawStart();
}

void RedrawStart() {
    if (!g_open) return;
    const std::vector<TileView> before = TileViews();
    const int focus = g_focus;
    Build(StartMonitor());
    ScrollStep(0);   // it stays exactly where it is, within the new end
    g_focus = SameTile(before, focus, TileViews());
    ShowFocus(false);   // it stays scrolled where it was
}

void RelayoutStart() {
    if (!g_open) return;
    SetStartMonitor(MonitorFromWindow(StartLayer()->Hwnd(), MONITOR_DEFAULTTONEAREST));
    SaveNameBox();   // as a tap elsewhere: its place was the old display's
    RedrawStart();
    StartLayer()->Place(StartMonitor(), {0, 0, StartMon().w, StartMon().h}, ui::StartScale());
}

void OpenStart(HMONITOR m) {
    ResetStartCorner();
    if (g_open) return;
    const auto start = std::chrono::steady_clock::now();
    ui::SetForegroundHome(nullptr);   // a splash's: an app that came forward under it is the one to remember
    ui::RememberForeground();
    CloseCharms(true);   // the bar or pane gives way (the Start charm opens Start)
    ResetZoom();
    Build(m);
    ++g_generation;
    StartLayer()->Place(m, {0, 0, StartMon().w, StartMon().h}, ui::StartScale());
    ScrollHome();   // Start reopens scrolled to the start [C]
    EnterView();
    const bool keyboard = StartLayer()->Show(true);
    g_active = keyboard;   // its WM_ACTIVATE came before g_open, so StartMessage skipped it
    ui::SetForegroundHome(StartLayer()->Hwnd());
    RaiseEdges();
    g_open = true;
    CloseSplash(false);   // now that Start covers it: hidden with the foreground, it would let an app come forward
    RefreshApps(g_app, PinnedIds());   // fresh for the next opening
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    Log("start: open in %.1f ms%s", ms, keyboard ? "" : "; Windows refused it the keyboard");
}

void CloseStart(bool animate) {
    if (!animate) CloseSplash(false);   // everything of Start's goes, also when only a splash is left of it
    if (!g_open) {
        if (!animate && StartLayer()) {   // it may still be animating out
            ++g_generation;
            StartLayer()->Hide();
        }
        return;
    }
    const auto hide = Leave(animate);
    if (!animate) {
        hide();
        return;
    }
    ui::Then(
        [] {
            ExitTiles();
            ui::Animate(StartBackground(), L"Opacity", 1, 0, motion::kStartExitBackgroundDelayMs, motion::kStartExitBackgroundMs, true);
        },
        hide);
}

void StopStart() {
    CloseStart(false);
    g_iconsDue = false;   // an import's: the next mode start asks for the icons itself
}

bool StartOpen() { return g_open; }

void StartToggle(HMONITOR monitor) {
    if (g_open) {
        CloseStart(true);
        ui::RestoreForeground();
    } else {
        OpenStart(monitor);
    }
}

// Start that Windows refused the foreground, or under a pane or the name box, gets no WM_ACTIVATE; or it came too early to tell.
void StartForeground(HWND w) {
    if (g_open && !g_active && w && !ui::IsOurs(w) && !PaneKept() && !IsInputWindow(w)) CloseStart(true);
}
