#include "menu.h"
#include <algorithm>
#include <memory>
#include <utility>
#include "edges.h"
#include "files.h"
#include "look.h"
#include "motion.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

std::unique_ptr<ui::Layer> g_layer;
wuc::ContainerVisual g_panel{nullptr};
wuc::SpriteVisual g_highlight{nullptr};
std::vector<MenuItem> g_items;
HWND g_owner = nullptr;
std::function<void()> g_outside;
bool g_open = false;
ui::Monitor g_mon{};
D2D1_RECT_F g_rect{};   // monitor DIPs
int g_focus = -1, g_hover = -1, g_pressed = -1;   // an item, or -1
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

void Choose(int i) {
    Log("menu: %ls", g_items[size_t(i)].name.c_str());
    const std::function<void()> invoke = g_items[size_t(i)].invoke;   // a copy: invoking may open another menu
    CloseMenu(false);
    invoke();
}

bool MenuMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_layer || !g_open) return false;
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        if (!GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi)) return false;
        const int at = ItemAt(g_layer->ToDip(pi.ptPixelLocation));
        if (msg == WM_POINTERDOWN) {
            g_pressed = IS_POINTER_FIRSTBUTTON_WPARAM(wp) ? at : -1;   // a right click chooses nothing
        } else if (msg == WM_POINTERUPDATE) {
            g_hover = pi.pointerType == PT_MOUSE ? at : -1;
        } else {
            const int pressed = std::exchange(g_pressed, -1);
            if (pressed >= 0 && pressed == at && !IS_POINTER_CANCELED_WPARAM(wp)) {   // a cancelled touch chooses nothing
                Choose(pressed);
                return true;
            }
        }
        SetHighlight();
        return true;
    }
    case WM_POINTERLEAVE:
        g_hover = -1;
        SetHighlight();
        return false;
    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE) {
            CloseMenu(true);
            if (g_owner) ui::Activate(g_owner);   // back to the pane or Start
            return true;
        }
        const int n = int(g_items.size());
        if (wp == VK_UP) {
            g_focus = g_focus <= 0 ? n - 1 : g_focus - 1;
        } else if (wp == VK_DOWN) {
            g_focus = (g_focus + 1) % n;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            Choose(g_focus);
            return true;
        }
        SetHighlight();
        return true;
    }
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) {
            if (ui::IsOurs(reinterpret_cast<HWND>(lp))) {
                CloseMenu(true);                   // a tap on the pane or Start: just the menu
            } else {
                const auto outside = g_outside;    // a tap outside everything [U]
                CloseMenu(true);
                if (outside) outside();
            }
        }
        return false;
    }
    return false;
}
}   // namespace

void OpenMenu(HMONITOR monitor, float size, D2D1_RECT_F anchor, bool below, std::vector<MenuItem> items, HWND owner,
              std::function<void()> outside) {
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
    const float w = look::kMenuWidth, h = 2 * look::kMenuPadY + float(g_items.size()) * look::kMenuItemHeight;
    const float x = std::clamp(anchor.left, 8.0f, g_mon.w - w - 8);
    const float y = below ? anchor.bottom + 8 : anchor.top - h - 8;
    g_rect = {x, y, x + w, y + h};
    g_panel.Children().RemoveAll();
    const wuc::SpriteVisual body = ui::Sprite(w, h, g_mon.scale, [w, h](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w, h}, look::kMenuColor);
        for (size_t i = 0; i < g_items.size(); ++i) {
            const float top = look::kMenuPadY + float(i) * look::kMenuItemHeight;
            ui::Text(dc, g_items[i].name, look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL,
                     {look::kMenuPadX, top, w - look::kMenuPadX, top + look::kMenuItemHeight}, look::kMenuTextColor,
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    });
    body.Offset({ui::Snap(x, g_mon.scale), ui::Snap(y, g_mon.scale), 0});
    g_panel.Children().InsertAtTop(body);
    g_highlight = ui::Fill(w, look::kMenuItemHeight, look::kMenuHover);
    g_highlight.IsVisible(false);
    g_panel.Children().InsertAtTop(g_highlight);
    g_focus = g_hover = g_pressed = -1;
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
        if (!animate && g_layer) {   // it may still be fading out
            ++g_generation;
            g_layer->Hide();
        }
        return;
    }
    g_open = false;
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
