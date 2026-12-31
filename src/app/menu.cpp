#include "menu.h"
#include <windowsx.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>
#include "edges.h"
#include "files.h"
#include "look.h"
#include "menu_rows.h"
#include "motion.h"
#include "pan_velocity.h"
#include "scroller.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr float kDoubleTapDip = 24;   // a finger's second tap lies this near its first. Windows' limit for the mouse is 4 pixels [C]
constexpr UINT_PTR kStepTimer = 1;    // on the menu's window, while notifications are to be drawn, or scroll
constexpr double kStepMs = 2;         // a step begins none after this long, as in apps_page.cpp
constexpr UINT kLiftMs = 100;         // how often a step that waits for a finger to go looks
constexpr float kAhead = 12 * look::kMenuNote;   // so far beyond what is seen they are drawn; twice as far they go again
constexpr ULONGLONG kWheelMs = 500;   // a click so soon after a notch only stops the list; then that creeps to its end, for as long again [C]
constexpr float kWheelVelocity = 500; // DIP/s per notch of the mouse wheel: about three notifications [C]

struct Spot {   // what lies under a pointer
    int row = -1;     // -1: nothing
    bool x = false;   // its X
    bool operator==(const Spot&) const = default;
};

std::unique_ptr<ui::Layer> g_layer;
std::unique_ptr<Scroller> g_scroller;
wuc::ContainerVisual g_panel{nullptr};
wuc::ContainerVisual g_content{nullptr};   // what scrolls; null: this menu has no such part
wuc::SpriteVisual g_highlight{nullptr}, g_xHighlight{nullptr};
wuc::SpriteVisual g_body{nullptr};         // the items
std::vector<wuc::SpriteVisual> g_notes;    // the notifications; null: not drawn yet
std::vector<MenuItem> g_items;
MenuRows g_rows;                           // their places
HWND g_owner = nullptr;
std::function<void()> g_outside;
bool g_open = false;
HWND g_closedOwner = nullptr;   // the last closed menu's, until MenuClosedBy has said yes
DWORD g_closedMs = 0;           // when that was
std::optional<POINT> g_chosenAt;   // where the tap was, in screen pixels, that closed it by choosing an item
HMONITOR g_monitor = nullptr;
float g_size = 1;
ui::Monitor g_mon{};
D2D1_RECT_F g_rect{};   // monitor DIPs
int g_focus = -1;       // the keyboard's row, or -1
Spot g_hover, g_pressed;
std::optional<UINT32> g_pointer;   // the pointer whose first button made the press
POINT g_mouse{};   // where the mouse last moved: a menu that opens under it highlights nothing
bool g_mouseWaits = false;   // the mouse is over it, and highlights what lies there once nothing scrolls any more
struct Pan {                 // g_pointer, if it is a finger or pen on the part that scrolls
    bool can = false;        // it is
    bool on = false;         // it has moved too far for a tap: it scrolls, and chooses nothing
    D2D1_POINT_2F at{};      // where it went down, or began to scroll
    float from = 0;          // the scroll then
    PanVelocity velocity;
} g_pan;
ULONGLONG g_coastMs = 0;     // when a fling or the wheel last began to scroll it (GetTickCount64); 0: a finger or key has moved it since
UINT g_stepEvery = 0;        // kStepTimer's time; 0: it is off
struct Dismissed {
    POINT at{};              // where the tap was, in screen pixels
    DWORD ms = 0;
};
std::optional<Dismissed> g_dismissed;   // the last X that was tapped in this menu
unsigned g_generation = 0;   // so an old close animation can't hide a newer opening

float Scrolled() { return std::min(g_scroller->Position(), g_rows.End()); }   // the last one that goes shortens the end at once
bool Moving() { return g_rows.End() > 0 && GetTickCount64() - std::max(g_scroller->MovedMs(), g_coastMs) < 100; }

void StepEvery(UINT ms) {   // 0: no more. One that runs isn't set again: a moving finger would put it off for ever
    if (ms == std::exchange(g_stepEvery, ms)) return;
    if (ms) SetTimer(g_layer->Hwnd(), kStepTimer, ms, nullptr);
    else KillTimer(g_layer->Hwnd(), kStepTimer);
}
void KeepStepping() { StepEvery(USER_TIMER_MINIMUM); }

Spot SpotAt(D2D1_POINT_2F p) {
    if (p.x < g_rect.left || p.x >= g_rect.right) return {};
    const int row = g_rows.At(p.y - g_rect.top - look::kMenuPadY, Scrolled());
    return {row, row >= 0 && row < g_rows.notes && p.x >= g_rect.right - look::kMenuX};
}

void Lay(const wuc::SpriteVisual& light, int row, float left, uint32_t color) {   // over the row, and it scrolls along
    const bool scrolls = row < g_rows.scrolling;
    const wuc::ContainerVisual on = scrolls ? g_content : g_panel;
    if (light.Parent() != on) {
        if (light.Parent()) light.Parent().Children().Remove(light);
        on.Children().InsertAtTop(light);
    }
    const float x = (scrolls ? 0 : g_rect.left) + left;
    const float y = scrolls ? g_rows.Top(row) : g_rect.top + look::kMenuPadY + g_rows.window + g_rows.Top(row) - g_rows.Top(g_rows.scrolling);
    light.Offset({ui::Snap(x, g_mon.scale), ui::Snap(y, g_mon.scale), 0});
    light.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(color));
}

void SetHighlight() {   // an X has a darker one of its own on its row's
    const bool pressed = g_pressed.row >= 0;
    const Spot on = pressed ? g_pressed : g_hover.row >= 0 ? g_hover : Spot{g_focus};
    g_highlight.IsVisible(on.row >= 0);
    g_xHighlight.IsVisible(on.x);
    if (on.row < 0) return;
    g_highlight.Size({g_highlight.Size().x, on.row < g_rows.notes ? look::kMenuNote : look::kMenuItemHeight});
    Lay(g_highlight, on.row, 0, pressed && !on.x ? look::kMenuPressed : look::kMenuHover);
    if (on.x) Lay(g_xHighlight, on.row, g_rect.right - g_rect.left - look::kMenuX, pressed ? look::kMenuPressed : look::kMenuHover);
}

void Unpress() {
    g_pointer.reset();
    g_pressed = {};
    g_pan = {};
    SetHighlight();
}

void Choose(int i, std::optional<POINT> at = {}) {
    if (g_items[size_t(i)].dismiss) Log("menu: a notification opened");
    else Log("menu: %ls", g_items[size_t(i)].name.c_str());
    const std::function<void()> invoke = g_items[size_t(i)].invoke;   // a copy: invoking may open another menu
    CloseMenu(false);
    g_chosenAt = at;
    invoke();
}

void Closed() {
    g_open = false;
    g_closedOwner = g_owner;
    g_closedMs = GetTickCount();
    g_chosenAt.reset();
    StepEvery(0);
}

void Gone() {   // hidden: the notifications' words and pictures go
    g_layer->Hide();
    g_items.clear();
    g_notes.clear();
    if (g_content) g_content.Children().RemoveAll();
}

void Hide(bool animate) {
    const unsigned generation = ++g_generation;
    if (!animate) return Gone();
    ui::Then([] { ui::Fade(g_panel, 0, motion::kPopupFadeMs); },
             [generation] {
                 if (generation == g_generation) Gone();
             });
}

wuc::SpriteVisual DrawNote(const MenuItem& note) {
    const float w = g_rect.right - g_rect.left, right = w - look::kMenuNoteRight;
    return ui::Sprite(w, look::kMenuNote, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        const float top = look::kMenuNotePadY, middle = top + look::kMenuNoteLine;
        const float time = right - ui::TextWidth(note.time, look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL);
        ui::Lines(dc, note.name, look::kMenuText, DWRITE_FONT_WEIGHT_SEMI_BOLD, look::kMenuNoteLine,
                  {look::kMenuPadX, top, time - look::kMenuTimeGap, middle}, look::kMenuTextColor);
        ui::Text(dc, note.time, look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL, {time, top, right, middle}, look::kMenuTimeColor,
                 DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        ui::Lines(dc, note.text, look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL, look::kMenuNoteLine,
                  {look::kMenuPadX, middle, right, middle + look::kMenuNoteLine}, look::kMenuNoteColor);
        ui::Glyph(dc, glyph::kCancel, look::kMenuXGlyph, {w - look::kMenuX, 0, w, look::kMenuNote}, look::kMenuXColor);
    });
}

float NamesLeft() {   // of the items
    const bool ticks = std::any_of(g_items.begin(), g_items.end(), [](const MenuItem& i) { return i.checked; });
    return look::kMenuPadX + (ticks ? look::kMenuTickColumn : 0);
}

wuc::SpriteVisual DrawItems(float w, float pad) {   // on the menu's colour, with `pad` above and below
    const std::vector<MenuItem>& items = g_items;
    const size_t first = size_t(g_rows.notes);
    const float left = NamesLeft();
    const float h = 2 * pad + float(g_rows.items) * look::kMenuItemHeight;
    return ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w, h}, look::kMenuColor);
        for (size_t i = first; i < items.size(); ++i) {
            const float top = pad + float(i - first) * look::kMenuItemHeight;
            ui::Text(dc, items[i].name, look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL,
                     {left, top, w - look::kMenuPadX, top + look::kMenuItemHeight}, look::kMenuTextColor,
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            if (items[i].checked)   // its box is wider than the glyph, or it could be cut
                ui::Glyph(dc, glyph::kTick, look::kMenuTick,
                          {look::kMenuPadX - 4, top, look::kMenuPadX + look::kMenuTick + 4, top + look::kMenuItemHeight},
                          look::kMenuTextColor);
            if (const float y = ui::Snap(top, g_mon.scale); items[i].line && i > 0)
                ui::FillRect(dc, {look::kMenuPadX, y, w - look::kMenuPadX, y + ui::Snap(1, g_mon.scale)}, look::kMenuLine);
        }
    });
}

MenuRows Rows() {
    const int notes = int(std::count_if(g_items.begin(), g_items.end(), [](const MenuItem& i) { return i.dismiss != nullptr; }));
    return PlaceRows(look::kMenuNote, look::kMenuItemHeight, notes, int(g_items.size()) - notes, g_mon.h - 16 - 2 * look::kMenuPadY);
}

// Everything in its place in g_rect, with the drawings there are. The notifications' are made step by step.
void Build() {
    const float s = g_mon.scale, w = g_rect.right - g_rect.left;
    const auto snap = [s](float dip) { return ui::Snap(dip, s); };
    if (g_content) g_content.Children().RemoveAll();   // first: without its parent it is closed, with all that is in it
    g_content = nullptr;
    g_panel.Children().RemoveAll();
    if (!g_body) g_body = DrawItems(w, g_rows.scrolling ? 0 : look::kMenuPadY);
    if (g_rows.scrolling) {
        const wuc::Compositor c = ui::Compositor();
        const wuc::SpriteVisual paper = ui::Fill(std::ceil(w * s) / s, std::ceil((g_rect.bottom - g_rect.top) * s) / s, look::kMenuColor);
        paper.Offset({snap(g_rect.left), snap(g_rect.top), 0});
        const float top = snap(g_rect.top + look::kMenuPadY), bottom = snap(g_rect.top + look::kMenuPadY + g_rows.window);
        const wuc::ContainerVisual window = c.CreateContainerVisual();
        window.Offset({snap(g_rect.left), top, 0});
        window.Size({paper.Size().x, bottom - top});
        window.Clip(c.CreateInsetClip());
        g_content = c.CreateContainerVisual();
        for (size_t i = 0; i < g_notes.size(); ++i) {
            if (!g_notes[i]) continue;
            g_notes[i].Offset({0, snap(g_rows.Top(int(i))), 0});
            g_content.Children().InsertAtBottom(g_notes[i]);
        }
        window.Children().InsertAtTop(g_content);
        g_panel.Children().InsertAtTop(paper);
        g_panel.Children().InsertAtTop(window);
        g_scroller->SetEnd(g_rows.End());
        g_scroller->Carry(g_content, s, L"Offset.Y");
    }
    if (g_rows.scrolling > g_rows.notes) {
        g_body.Offset({0, snap(g_rows.Top(g_rows.notes)), 0});
        g_content.Children().InsertAtBottom(g_body);
    } else {
        g_body.Offset({snap(g_rect.left), snap(g_rows.scrolling ? g_rect.top + look::kMenuPadY + g_rows.window : g_rect.top), 0});
        g_panel.Children().InsertAtTop(g_body);
    }
    g_highlight = ui::Fill(w, look::kMenuItemHeight, look::kMenuHover);
    g_xHighlight = ui::Fill(look::kMenuX, look::kMenuNote, look::kMenuHover);
}

float Beyond(int row) {   // how far it is from what is seen; 0: it is seen, at least in part
    const float at = Scrolled();
    return std::max({0.0f, g_rows.Top(row) - at - g_rows.window, at - g_rows.Top(row + 1)});
}

// Draws the nearest notifications that aren't yet, for about kStepMs, and goes on while there is something to do. Under a finger
// only those that are about to be seen: now and then Windows takes 10 ms for a drawing, to make room.
void Step() {
    const bool held = g_pointer || TouchedLately(), moving = Moving();
    const auto start = std::chrono::steady_clock::now();
    bool waits = false;   // for the finger to go
    for (;;) {
        int next = -1;
        for (int i = 0; i < g_rows.notes; ++i) {
            wuc::SpriteVisual& note = g_notes[size_t(i)];
            if (!note && Beyond(i) < kAhead && (next < 0 || Beyond(i) < Beyond(next))) next = i;
            if (note && Beyond(i) > 2 * kAhead) {   // each takes up to 0.6 MB, and there can be hundreds
                g_content.Children().Remove(note);
                note = nullptr;
            }
        }
        waits = next >= 0 && held && Beyond(next) >= look::kMenuNote;
        if (next < 0 || waits) break;
        if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() > kStepMs) return KeepStepping();
        const wuc::SpriteVisual note = g_notes[size_t(next)] = DrawNote(g_items[size_t(next)]);
        note.Offset({0, ui::Snap(g_rows.Top(next), g_mon.scale), 0});
        g_content.Children().InsertAtBottom(note);   // below the highlight
    }
    if (moving) return KeepStepping();
    if (std::exchange(g_mouseWaits, false)) {
        g_hover = SpotAt(g_layer->ToDip(g_mouse));
        SetHighlight();
    }
    StepEvery(waits ? kLiftMs : 0);
}

void ScrollTo(float position) {
    g_coastMs = 0;
    g_scroller->ScrollTo(std::clamp(position, 0.0f, g_rows.End()));
    KeepStepping();
}

// The X of a notification, tapped at `at`, or without that the Delete key. The menu's top stays where it is, so the next one's X
// lies where this one's was.
void Dismiss(int row, std::optional<POINT> at = {}) {
    Log("menu: a notification dismissed");
    Unpress();   // by Delete: a finger that holds one below would open the next one
    const std::function<void()> dismiss = g_items[size_t(row)].dismiss;
    g_items.erase(g_items.begin() + row);
    g_notes.erase(g_notes.begin() + row);
    if (g_notes.empty()) std::erase_if(g_items, [](const MenuItem& i) { return i.ofNotes; });
    const MenuRows was = std::exchange(g_rows, Rows());
    if (g_rows.items != was.items || !g_rows.scrolling) g_body = nullptr;   // drawn again
    g_rect.bottom = g_rect.top + 2 * look::kMenuPadY + g_rows.Height();
    Build();
    if (was.End() > 0) ScrollTo(Scrolled());
    g_dismissed.reset();
    if (at) g_dismissed = {*at, GetTickCount()};
    g_focus = at ? -1 : std::min(row, g_rows.notes - 1);
    g_hover = {};
    if (g_focus >= 0) ScrollTo(g_rows.Showing(g_focus, Scrolled()));
    if (g_rows.Height() != was.Height()) {
        g_layer->Place(g_monitor, g_rect, g_size);
        RaiseEdges();
    }
    KeepStepping();
    SetHighlight();
    dismiss();
}

void PanTo(D2D1_POINT_2F p, DWORD ms) {
    g_pan.velocity.Add(p.y, ms);
    if (!g_pan.on) {
        if (std::hypot(p.x - g_pan.at.x, p.y - g_pan.at.y) < look::kTapSlop) return;
        g_pan.on = true;
        g_pan.at = p;   // from here, so the list doesn't jump by the slop
        g_pressed = {};
        g_focus = -1;   // Enter must not choose what has gone from the screen
    }
    ScrollTo(g_pan.from - (p.y - g_pan.at.y));
}

void OnWheel(int delta, POINT at) {
    if (g_pointer || (delta > 0 ? Scrolled() <= 0 : Scrolled() >= g_rows.End())) return;
    g_focus = -1;
    g_hover = {};
    g_mouse = at;
    g_mouseWaits = true;
    g_coastMs = GetTickCount64();
    if (delta % WHEEL_DELTA == 0) g_scroller->ScrollBy(-float(delta / WHEEL_DELTA) * kWheelVelocity);
    else g_scroller->ScrollStep(-float(delta) * look::kTouchpadDip);   // a touchpad's fine steps
    KeepStepping();
    SetHighlight();
}

bool Near(POINT a, POINT b) { return std::hypot(float(a.x - b.x), float(a.y - b.y)) <= kDoubleTapDip * g_mon.scale; }

bool FadingMessage(UINT msg, LRESULT& result) {   // a press on it doesn't take the foreground, or Windows would pick a window as it hides
    if (msg == WM_POINTERACTIVATE) result = PA_NOACTIVATE;
    else if (msg == WM_MOUSEACTIVATE) result = MA_NOACTIVATE;
    else return false;
    return true;
}

bool MenuMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result) {
    if (!g_layer) return false;
    if (!g_open) return FadingMessage(msg, result);
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        const UINT32 id = GET_POINTERID_WPARAM(wp);
        const bool info = GetPointerInfo(id, &pi) != FALSE;
        if (!info && msg != WM_POINTERUP) return false;   // a release still unpresses
        const D2D1_POINT_2F p = g_layer->ToDip(pi.ptPixelLocation);
        const Spot at = info ? SpotAt(p) : Spot{};
        if (msg == WM_POINTERDOWN) {
            POINTER_INFO old{};
            if (!IS_POINTER_FIRSTBUTTON_WPARAM(wp)) return true;   // a right or middle click chooses nothing
            // nor does a second finger; a release that never came doesn't block the next press
            if (g_pointer && g_pointer != id && GetPointerInfo(*g_pointer, &old) && (old.pointerFlags & POINTER_FLAG_INCONTACT))
                return true;
            g_pointer = id;
            g_pressed = at;
            // The second tap of a double tap on the last X: what lies there now isn't what was meant.
            if (g_dismissed && !at.x && int(pi.dwTime - g_dismissed->ms) <= int(GetDoubleClickTime()) && Near(pi.ptPixelLocation, g_dismissed->at))
                g_pressed = {};
            g_pan = {};
            if (at.row >= 0 && at.row < g_rows.scrolling) {
                const bool finger = pi.pointerType != PT_MOUSE;   // the mouse doesn't drag it
                // This press only stops it: what the user saw there has moved on. The mouse can't miss any more once it only creeps.
                if (g_coastMs && Moving() && (finger || GetTickCount64() - g_coastMs < kWheelMs)) g_pressed = {};
                ScrollTo(Scrolled());
                g_pan = {.can = finger, .at = p, .from = Scrolled()};
                g_pan.velocity.Add(p.y, pi.dwTime);
            }
        } else if (msg == WM_POINTERUPDATE) {
            // the first button let go while another is held: no release of its own will come
            if (g_pointer == id && !IS_POINTER_FIRSTBUTTON_WPARAM(wp)) Unpress();
            if (g_pointer == id && g_pan.can) PanTo(p, pi.dwTime);
            if (pi.pointerType != PT_MOUSE) {
                g_hover = {};
            } else if (pi.ptPixelLocation.x != g_mouse.x || pi.ptPixelLocation.y != g_mouse.y) {
                g_mouse = pi.ptPixelLocation;
                g_mouseWaits = Moving();
                g_hover = g_mouseWaits ? Spot{} : at;
                g_focus = -1;   // the mouse takes over from the keyboard: Enter only chooses what is highlighted
            }
        } else {
            if (g_pointer != id) return true;
            const bool canceled = IS_POINTER_CANCELED_WPARAM(wp);
            if (g_pan.can && info && !canceled) PanTo(p, pi.dwTime);   // it can lift past the slop with no update having reported it
            const Spot pressed = g_pressed;
            const Pan pan = g_pan;
            Unpress();
            if (pan.on && !canceled) {   // the fling; a finger that stopped before lifting has none
                g_coastMs = GetTickCount64();
                g_scroller->ScrollBy(-pan.velocity.Velocity());
            } else if (pressed.row >= 0 && pressed == at && !canceled) {   // a cancelled touch chooses nothing
                if (!pressed.x) {
                    Choose(pressed.row, pi.ptPixelLocation);
                    return true;
                }
                Dismiss(pressed.row, pi.ptPixelLocation);
                if (pi.pointerType == PT_MOUSE) g_hover = SpotAt(p);   // it rests on the next one's X
            }
        }
        SetHighlight();
        return true;
    }
    case WM_POINTERCAPTURECHANGED:   // its release won't come
        if (g_pointer == UINT32(GET_POINTERID_WPARAM(wp))) Unpress();
        return true;
    case WM_POINTERLEAVE:
        g_hover = {};
        g_mouseWaits = false;
        SetHighlight();
        return false;
    case WM_POINTERWHEEL:
    case WM_MOUSEWHEEL:
        if (g_rows.End() <= 0) return false;
        OnWheel(GET_WHEEL_DELTA_WPARAM(wp), {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return true;
    case WM_TIMER:
        if (wp != kStepTimer) return false;
        Step();
        return true;
    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE) {
            CloseMenu(true);   // back to the pane or Start
            return true;
        }
        const int n = int(g_items.size());
        if (wp == VK_UP) {
            g_focus = g_focus <= 0 ? n - 1 : g_focus - 1;
            g_hover = {};   // the keyboard takes over from the mouse
        } else if (wp == VK_DOWN) {
            g_focus = (g_focus + 1) % n;
            g_hover = {};
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            Choose(g_focus);
            return true;
        } else if (wp == VK_DELETE && g_focus >= 0 && g_focus < g_rows.notes) {
            if (!(HIWORD(lp) & KF_REPEAT)) Dismiss(g_focus);   // held down, it doesn't take them all
            return true;
        }
        if ((wp == VK_UP || wp == VK_DOWN) && g_rows.End() > 0) {
            g_mouseWaits = false;
            ScrollTo(g_rows.Showing(g_focus, Scrolled()));
        }
        SetHighlight();
        return true;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) {   // something else has the foreground now: nothing to give back
            Closed();
            Hide(true);
            const auto outside = g_outside;   // a copy: it may open another menu
            // a tap on the pane or Start: just the menu; outside everything: the rest too [U]
            if (outside && !ui::IsOurs(reinterpret_cast<HWND>(lp))) outside();
        }
        return false;
    }
    return false;
}
}   // namespace

void OpenMenu(HMONITOR monitor, float size, D2D1_RECT_F anchor, bool below, std::vector<MenuItem> items, HWND owner,
              std::function<void()> outside, bool keyboard) {
    if (!g_layer) {
        g_layer = std::make_unique<ui::Layer>(0, MenuMessage);
        // What a scroll brings into view is only known, and drawn, once the compositor tells: it can be later than the next step.
        g_scroller = std::make_unique<Scroller>([] { if (g_open) KeepStepping(); });
        g_panel = ui::Compositor().CreateContainerVisual();
        g_layer->Root().Children().InsertAtTop(g_panel);
    }
    ++g_generation;
    g_items = std::move(items);
    g_owner = owner;
    g_outside = std::move(outside);
    g_monitor = monitor;
    g_size = size;
    g_mon = ui::MonitorOf(monitor, size);
    g_rows = Rows();
    const bool notes = g_rows.notes > 0;
    const float left = NamesLeft();
    float w = notes ? look::kMenuNotesWidth : look::kMenuWidth;
    for (const MenuItem& i : g_items) {   // a DIP to spare, so that rounding never cuts the longest; whole pixels
        if (i.dismiss) continue;
        const float need = left + ui::TextWidth(i.name, look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL) + 1 + look::kMenuPadX;
        w = std::max(w, std::ceil(need * g_mon.scale) / g_mon.scale);
    }
    const float h = 2 * look::kMenuPadY + g_rows.Height();
    float x = std::clamp(anchor.left, 8.0f, g_mon.w - w - 8);
    const auto fits = [h](float top) { return top >= 8 && top + h <= g_mon.h - 8; };
    float y = anchor.bottom + 8, other = anchor.top - h - 8;
    if (!below) std::swap(y, other);
    if (!fits(y) && fits(other)) y = other;
    if (notes && !fits(y)) {   // beside it: on its right, or on its left if only that has room
        const float right = anchor.right + 8, onLeft = anchor.left - 8 - w;
        x = right + w > g_mon.w - 8 && onLeft >= 8 ? onLeft : std::clamp(right, 8.0f, g_mon.w - w - 8);
    }
    y = std::clamp(y, 8.0f, std::max(8.0f, g_mon.h - h - 8));   // no room on either side: over the anchor
    g_rect = {x, y, x + w, y + h};
    g_body = nullptr;
    g_notes.assign(size_t(g_rows.notes), nullptr);
    g_scroller->ScrollHome();
    Build();
    g_focus = keyboard ? 0 : -1;
    g_hover = {};
    g_mouseWaits = false;
    g_coastMs = 0;
    g_dismissed.reset();
    GetCursorPos(&g_mouse);
    Unpress();
    g_layer->Place(monitor, g_rect, size);
    g_panel.StopAnimation(L"Offset.Y");
    g_panel.Offset({0, motion::kPopupDip, 0});   // flies up into place
    ui::JumpOpacity(g_panel, 0);
    g_layer->Show(true);
    RaiseEdges();
    ui::Move(g_panel, L"Offset.Y", 0, motion::kPopupMs);
    ui::Fade(g_panel, 1, motion::kPopupFadeMs);
    g_open = true;
    if (notes) KeepStepping();
    Log("menu: open");
}

void CloseMenu(bool animate) {
    if (!g_open) {
        if (!animate && g_layer) Hide(false);   // it may still be fading out
        return;
    }
    Closed();   // first, so the WM_ACTIVATE it gets as the owner takes over does nothing
    // Hidden with the foreground, it would let Windows pick the next window: if that is an app, Start closes.
    if (GetForegroundWindow() == g_layer->Hwnd()) ui::ActivateInPlace(g_owner);
    Hide(animate);
}

bool MenuOpen() { return g_open; }

bool MenuClosedBy(HWND owner, POINT at, bool* secondTap) {
    // A message has the time of its input, on GetTickCount's clock, which moves in steps of 16 ms: hence the 30, too short
    // for another tap. The other bound is far beyond any delay; without one, a menu from 25 days ago would count.
    const int after = int(DWORD(GetMessageTime()) - g_closedMs);
    if (!owner || g_closedOwner != owner || after < -10'000) return false;
    if (g_chosenAt && after <= int(GetDoubleClickTime()) && Near(at, *g_chosenAt)) {   // a third one too
        if (secondTap) *secondTap = true;
        return true;
    }
    if (after > 30) return false;
    g_closedOwner = nullptr;
    return true;
}
