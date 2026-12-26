#include "menu.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>
#include "edges.h"
#include "files.h"
#include "look.h"
#include "motion.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr float kDoubleTapDip = 24;   // a finger's second tap lies this near its first. Windows' limit for the mouse is 4 pixels [C]

std::unique_ptr<ui::Layer> g_layer;
wuc::ContainerVisual g_panel{nullptr};
wuc::SpriteVisual g_highlight{nullptr};
std::vector<MenuItem> g_items;
HWND g_owner = nullptr;
std::function<void()> g_outside;
bool g_open = false;
HWND g_closedOwner = nullptr;   // the last closed menu's, until MenuClosedBy has said yes
DWORD g_closedMs = 0;           // when that was
std::optional<POINT> g_chosenAt;   // where the tap was, in screen pixels, that closed it by choosing an item
ui::Monitor g_mon{};
D2D1_RECT_F g_rect{};   // monitor DIPs
int g_focus = -1, g_hover = -1, g_pressed = -1;   // an item, or -1
std::optional<UINT32> g_pointer;   // the pointer whose first button made the press
POINT g_mouse{};   // where the mouse last moved: a menu that opens under it highlights nothing
unsigned g_generation = 0;   // so an old close animation can't hide a newer opening

int ItemAt(D2D1_POINT_2F p) {
    if (p.x < g_rect.left || p.x >= g_rect.right) return -1;
    const float y = p.y - g_rect.top - look::kMenuPadY;
    const int i = y < 0 ? -1 : int(y / look::kMenuItemHeight);
    return i < int(g_items.size()) ? i : -1;
}

void SetHighlight() {
    const int i = g_pressed >= 0 ? g_pressed : g_hover >= 0 ? g_hover : g_focus;
    g_highlight.IsVisible(i >= 0);
    if (i < 0) return;
    const float top = g_rect.top + look::kMenuPadY + float(i) * look::kMenuItemHeight;
    g_highlight.Offset({ui::Snap(g_rect.left, g_mon.scale), ui::Snap(top, g_mon.scale), 0});
    g_highlight.Brush().as<wuc::CompositionColorBrush>().Color(
        ui::ColorOf(i == g_pressed ? look::kMenuPressed : look::kMenuHover));
}

void Unpress() {
    g_pointer.reset();
    g_pressed = -1;
    SetHighlight();
}

void Choose(int i, std::optional<POINT> at = {}) {
    Log("menu: %ls", g_items[size_t(i)].name.c_str());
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
}

void Hide(bool animate) {
    const unsigned generation = ++g_generation;
    if (!animate) {
        g_layer->Hide();
        return;
    }
    ui::Then([] { ui::Fade(g_panel, 0, motion::kPopupFadeMs); },
             [generation] {
                 if (generation == g_generation) g_layer->Hide();
             });
}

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
        const int at = info ? ItemAt(g_layer->ToDip(pi.ptPixelLocation)) : -1;
        if (msg == WM_POINTERDOWN) {
            POINTER_INFO old{};
            if (!IS_POINTER_FIRSTBUTTON_WPARAM(wp)) return true;   // a right or middle click chooses nothing
            // nor does a second finger; a release that never came doesn't block the next press
            if (g_pointer && g_pointer != id && GetPointerInfo(*g_pointer, &old) && (old.pointerFlags & POINTER_FLAG_INCONTACT))
                return true;
            g_pointer = id;
            g_pressed = at;
        } else if (msg == WM_POINTERUPDATE) {
            // the first button let go while another is held: no release of its own will come
            if (g_pointer == id && !IS_POINTER_FIRSTBUTTON_WPARAM(wp)) Unpress();
            if (pi.pointerType != PT_MOUSE) {
                g_hover = -1;
            } else if (pi.ptPixelLocation.x != g_mouse.x || pi.ptPixelLocation.y != g_mouse.y) {
                g_mouse = pi.ptPixelLocation;
                g_hover = at;
                g_focus = -1;   // the mouse takes over from the keyboard: Enter only chooses what is highlighted
            }
        } else {
            if (g_pointer != id) return true;
            const int pressed = g_pressed;
            Unpress();
            if (pressed >= 0 && pressed == at && !IS_POINTER_CANCELED_WPARAM(wp)) {   // a cancelled touch chooses nothing
                Choose(pressed, pi.ptPixelLocation);
                return true;
            }
        }
        SetHighlight();
        return true;
    }
    case WM_POINTERCAPTURECHANGED:   // its release won't come
        if (g_pointer == UINT32(GET_POINTERID_WPARAM(wp))) Unpress();
        return true;
    case WM_POINTERLEAVE:
        g_hover = -1;
        SetHighlight();
        return false;
    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE) {
            CloseMenu(true);   // back to the pane or Start
            return true;
        }
        const int n = int(g_items.size());
        if (wp == VK_UP) {
            g_focus = g_focus <= 0 ? n - 1 : g_focus - 1;
            g_hover = -1;   // the keyboard takes over from the mouse
        } else if (wp == VK_DOWN) {
            g_focus = (g_focus + 1) % n;
            g_hover = -1;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            Choose(g_focus);
            return true;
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
        g_panel = ui::Compositor().CreateContainerVisual();
        g_layer->Root().Children().InsertAtTop(g_panel);
    }
    ++g_generation;
    g_items = std::move(items);
    g_owner = owner;
    g_outside = std::move(outside);
    g_mon = ui::MonitorOf(monitor, size);
    const bool ticks = std::any_of(g_items.begin(), g_items.end(), [](const MenuItem& i) { return i.checked; });
    const float left = look::kMenuPadX + (ticks ? look::kMenuTickColumn : 0);   // the names' left edge
    float w = look::kMenuWidth;
    for (const MenuItem& i : g_items) {   // a DIP to spare, so that rounding never cuts the longest; whole pixels
        const float need = left + ui::TextWidth(i.name, look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL) + 1 + look::kMenuPadX;
        w = std::max(w, std::ceil(need * g_mon.scale) / g_mon.scale);
    }
    const float h = 2 * look::kMenuPadY + float(g_items.size()) * look::kMenuItemHeight;
    const float x = std::clamp(anchor.left, 8.0f, g_mon.w - w - 8);
    const auto fits = [h](float top) { return top >= 8 && top + h <= g_mon.h - 8; };
    float y = anchor.bottom + 8, other = anchor.top - h - 8;
    if (!below) std::swap(y, other);
    if (!fits(y) && fits(other)) y = other;
    y = std::clamp(y, 8.0f, std::max(8.0f, g_mon.h - h - 8));   // no room on either side: over the anchor
    g_rect = {x, y, x + w, y + h};
    g_panel.Children().RemoveAll();
    const wuc::SpriteVisual body = ui::Sprite(w, h, g_mon.scale, [w, h, left](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w, h}, look::kMenuColor);
        for (size_t i = 0; i < g_items.size(); ++i) {
            const float top = look::kMenuPadY + float(i) * look::kMenuItemHeight;
            ui::Text(dc, g_items[i].name, look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL,
                     {left, top, w - look::kMenuPadX, top + look::kMenuItemHeight}, look::kMenuTextColor,
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            if (g_items[i].checked)   // its box is wider than the glyph, or it could be cut
                ui::Glyph(dc, glyph::kTick, look::kMenuTick,
                          {look::kMenuPadX - 4, top, look::kMenuPadX + look::kMenuTick + 4, top + look::kMenuItemHeight},
                          look::kMenuTextColor);
            if (const float y = ui::Snap(top, g_mon.scale); g_items[i].line)
                ui::FillRect(dc, {look::kMenuPadX, y, w - look::kMenuPadX, y + ui::Snap(1, g_mon.scale)}, look::kMenuLine);
        }
    });
    body.Offset({ui::Snap(x, g_mon.scale), ui::Snap(y, g_mon.scale), 0});
    g_panel.Children().InsertAtTop(body);
    g_highlight = ui::Fill(w, look::kMenuItemHeight, look::kMenuHover);
    g_panel.Children().InsertAtTop(g_highlight);
    g_focus = keyboard ? 0 : -1;
    g_hover = -1;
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
    if (g_chosenAt && after <= int(GetDoubleClickTime()) &&
        std::hypot(float(at.x - g_chosenAt->x), float(at.y - g_chosenAt->y)) <= kDoubleTapDip * g_mon.scale) {   // a third one too
        if (secondTap) *secondTap = true;
        return true;
    }
    if (after > 30) return false;
    g_closedOwner = nullptr;
    return true;
}
