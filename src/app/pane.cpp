#include "pane.h"
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "actions.h"
#include "charms.h"
#include "edges.h"
#include "files.h"
#include "look.h"
#include "motion.h"
#include "power.h"
#include "start.h"
#include "status.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr wchar_t kReleases[] = L"https://github.com/ptrkhh/metro11/releases";

struct Item {   // something to tap, click or reach with the keyboard
    D2D1_RECT_F rect;   // DIPs from the pane's top-left
    std::function<void()> invoke;
    wuc::SpriteVisual visual{nullptr};
};

std::unique_ptr<ui::Layer> g_layer;
wuc::ContainerVisual g_panel{nullptr};   // the pane's content; its Offset.x slides it in and out
wuc::SpriteVisual g_highlight{nullptr};
std::vector<Item> g_items;
Page g_page = Page::Settings;
bool g_open = false;
bool g_paneActive = false;   // the pane has the foreground (see OnForeground)
HMONITOR g_monitor = nullptr;
ui::Monitor g_mon{};
int g_focus = -1, g_hover = -1, g_pressed = -1;   // an item, or -1
float g_downX = 0, g_downY = 0;
unsigned g_generation = 0;   // so an old close animation can't hide a newer opening
D2D1_RECT_F g_powerRect{};   // the Power button, in pane DIPs

HWINEVENTHOOK g_foreground = nullptr;   // installed while the pane is open
HWND g_windowsPanel = nullptr;          // Windows' panel, opened from the pane, once it took the foreground
uint64_t g_awaitPanelUntil = 0;         // a Windows panel was asked for: the next foreground window of Windows' own is it

bool KeptForWindowsPanel() { return g_windowsPanel || GetTickCount64() < g_awaitPanelUntil; }

// Windows' own panels: Quick Settings and the Wi-Fi list (ShellHost), Notification Center (ShellExperienceHost),
// the input switcher and touch keyboard (TextInputHost). The probe on the 2-in-1 saw the first two.
bool IsWindowsPanel(HWND w) {
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return false;
    wchar_t path[MAX_PATH] = L"";
    DWORD size = MAX_PATH;
    const bool named = QueryFullProcessImageNameW(process, 0, path, &size) != FALSE;
    CloseHandle(process);
    if (!named) return false;
    const std::wstring exe = std::filesystem::path(path).filename().wstring();
    for (const wchar_t* host : {L"ShellHost.exe", L"ShellExperienceHost.exe", L"TextInputHost.exe"})
        if (_wcsicmp(exe.c_str(), host) == 0) return true;
    return false;
}

void CALLBACK OnForeground(HWINEVENTHOOK, DWORD, HWND w, LONG, LONG, DWORD, DWORD) {
    if (!g_open || !w) return;
    if (ui::IsOurs(w)) {   // back on the pane (Windows' panel closed with Esc): a tap outside closes it again
        g_windowsPanel = nullptr;
        g_awaitPanelUntil = 0;
        return;
    }
    if (!KeptForWindowsPanel()) {   // WM_ACTIVATE does the light dismiss, unless Windows refused the pane the foreground
        if (!g_paneActive) CloseCharms(true);
        return;
    }
    if (w == g_windowsPanel) return;
    if (IsWindowsPanel(w)) {   // the panel we asked for (or the next one of Windows', e.g. Quick Settings -> its Wi-Fi page)
        g_windowsPanel = w;
        g_awaitPanelUntil = 0;
        return;
    }
    CloseCharms(true); CloseStart(true);   // anything else: the user moved on (an app, the desktop, the taskbar)
}

std::unique_ptr<ui::Layer> g_menu;
wuc::ContainerVisual g_menuPanel{nullptr};
wuc::SpriteVisual g_menuHighlight{nullptr};
bool g_menuOpen = false;
D2D1_RECT_F g_menuRect{};   // monitor DIPs
int g_menuFocus = -1, g_menuHover = -1, g_menuPressed = -1;
unsigned g_menuGeneration = 0;
constexpr const wchar_t* kPowerNames[] = {L"Sleep", L"Shut down", L"Restart"};   // Windows 8.1's order

float PanelX() { return ui::Snap(g_mon.w - look::kPaneWidth, g_mon.scale); }   // whole pixels, so the pane's text stays sharp

void SetHighlight() {
    const int i = g_pressed >= 0 ? g_pressed : g_hover >= 0 ? g_hover : g_focus;
    g_highlight.IsVisible(i >= 0);
    if (i < 0) return;
    const D2D1_RECT_F& r = g_items[size_t(i)].rect;
    g_highlight.Offset({ui::Snap(r.left, g_mon.scale), ui::Snap(r.top, g_mon.scale), 0});
    g_highlight.Size({r.right - r.left, r.bottom - r.top});
    g_highlight.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(i == g_pressed ? look::kPressed : look::kHover));
}

void AddText(const std::wstring& text, float size, DWRITE_FONT_WEIGHT weight, uint32_t argb, D2D1_RECT_F r) {
    const float w = r.right - r.left, h = r.bottom - r.top;
    const wuc::SpriteVisual v = ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::Text(dc, text, size, weight, {0, 0, w, h}, argb, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
    v.Offset({ui::Snap(r.left, g_mon.scale), ui::Snap(r.top, g_mon.scale), 0});
    g_panel.Children().InsertAtTop(v);
}

void AddItem(D2D1_RECT_F r, std::function<void()> invoke, const ui::DrawFn& draw) {
    const wuc::SpriteVisual v = ui::Sprite(r.right - r.left, r.bottom - r.top, g_mon.scale, draw);
    v.Offset({ui::Snap(r.left, g_mon.scale), ui::Snap(r.top, g_mon.scale), 0});
    g_panel.Children().InsertAtTop(v);
    g_items.push_back({r, std::move(invoke), v});
}

// A line of text across the pane that does something, like Windows 8.1's "Control Panel" or "PC info".
void AddLink(float y, const std::wstring& text, float size, std::function<void()> invoke) {
    const float left = look::kPanePad - 8, w = look::kPaneWidth - 2 * look::kPanePad + 16, h = look::kPaneItemHeight;
    AddItem({left, y, left + w, y + h}, std::move(invoke), [text, size, w, h](ID2D1DeviceContext* dc) {
        ui::Text(dc, text, size, DWRITE_FONT_WEIGHT_SEMI_LIGHT, {8, 0, w - 8, h}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
}

void BuildSettings() {
    const float pad = look::kPanePad, top = look::kPaneTop, right = look::kPaneWidth - pad;
    const HMONITOR m = g_monitor;
    AddText(L"Settings", look::kPaneTitle, DWRITE_FONT_WEIGHT_LIGHT, look::kText, {pad, top, right, top + 40});
    AddText(L"Windows 8 mode", look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText, {pad, top + 40, right, top + 64});
    AddLink(top + 88, L"Exit Windows 8 mode", look::kPaneItem, [m] { Do(Action::ExitMode, m); });
    AddLink(top + 88 + look::kPaneItemHeight, L"About", look::kPaneItem, [m] { Do(Action::About, m); });

    // Six quick buttons above "Change PC settings", each with its value under the icon.
    const Network net = GetNetwork();
    const auto volume = GetVolume();
    const std::wstring language = InputLanguage(ui::PreviousForeground());
    struct Quick {
        Action action;
        wchar_t icon;
        std::wstring value;
    };
    const Quick quick[] = {
        {Action::WiFi, net.connected && !net.wifi ? glyph::kEthernet : glyph::kWifi, net.connected ? net.name : L"Not connected"},
        {Action::Volume, volume && volume->muted ? glyph::kMute : glyph::kVolume,
         volume ? std::to_wstring(volume->percent) : L"No sound"},
        {Action::Screen, glyph::kBrightness, L"Screen"},
        {Action::Notifications, glyph::kNotifications, L"Notifications"},
        {Action::Power, glyph::kPower, L"Power"},
        {Action::Keyboard, glyph::kKeyboard, language.empty() ? L"Keyboard" : language},
    };
    const float linkTop = g_mon.h - look::kPaneBottom - look::kPaneItemHeight;
    const float qw = (look::kPaneWidth - 2 * pad - 2 * look::kQuickGap) / 3, qh = look::kQuickHeight;
    const float gridTop = linkTop - 16 - 2 * qh - look::kQuickGap;
    for (int i = 0; i < 6; ++i) {
        const float x = pad + float(i % 3) * (qw + look::kQuickGap), y = gridTop + float(i / 3) * (qh + look::kQuickGap);
        const Quick q = quick[i];
        if (q.action == Action::Power) g_powerRect = {x, y, x + qw, y + qh};
        AddItem({x, y, x + qw, y + qh}, [q, m] { Do(q.action, m); }, [q, qw, qh](ID2D1DeviceContext* dc) {
            ui::FillRect(dc, {0, 0, qw, qh}, look::kQuickColor);
            ui::Glyph(dc, q.icon, look::kQuickIcon, {0, 6, qw, 40}, look::kText);
            ui::Text(dc, q.value, look::kQuickValue, DWRITE_FONT_WEIGHT_NORMAL, {4, 44, qw - 4, qh - 6}, look::kText,
                     DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        });
    }
    AddLink(linkTop, L"Change PC settings", look::kPaneSubtitle, [m] { Do(Action::PcSettings, m); });
}

void BuildAbout() {
    const float pad = look::kPanePad, top = look::kPaneTop, right = look::kPaneWidth - pad;
    const HMONITOR m = g_monitor;
    AddItem({pad - 12, top, pad + 28, top + 40}, [m] { OpenPane(m, Page::Settings); }, [](ID2D1DeviceContext* dc) {
        ui::Glyph(dc, glyph::kBack, 20, {0, 0, 40, 40}, look::kText);
    });
    AddText(L"About", look::kPaneTitle, DWRITE_FONT_WEIGHT_LIGHT, look::kText, {pad + 36, top, right, top + 40});
    const float y = top + 72;
    AddText(L"metro11 " METRO11_VERSION, look::kPaneItem, DWRITE_FONT_WEIGHT_SEMI_LIGHT, look::kText, {pad, y, right, y + 32});
    AddText(L"Windows 8.1's touch UI on Windows 11.", look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText,
            {pad, y + 32, right, y + 56});
    AddLink(y + 72, L"Releases on GitHub", look::kPaneSubtitle, [] {
        ShellExecuteW(nullptr, L"open", kReleases, nullptr, nullptr, SW_SHOWNORMAL);   // the user's browser
        CloseCharms(true);
    });
    AddText(L"Motion values from WinJS (MIT licence).", look::kPaneSmall, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText,
            {pad, y + 124, right, y + 148});
}

void CloseMenu(bool animate) {
    if (!g_menuOpen) return;
    g_menuOpen = false;
    const unsigned generation = ++g_menuGeneration;
    if (!animate) {
        g_menu->Hide();
        return;
    }
    ui::Then([] { ui::Fade(g_menuPanel, 0, motion::kPopupFadeMs); },
             [generation] {
                 if (generation == g_menuGeneration) g_menu->Hide();
             });
}

void ChoosePower(int i) {
    Log("pane: %ls", kPowerNames[i]);
    const HWND window = g_layer->Hwnd();
    CloseCharms(false);   // nothing of ours stays on screen
    if (i == 0) PowerSleep(window);
    else PowerOff(i == 2);
}

int MenuItemAt(D2D1_POINT_2F p) {
    if (p.x < g_menuRect.left || p.x >= g_menuRect.right) return -1;
    const float y = p.y - g_menuRect.top - look::kMenuPadY;
    const int i = y < 0 ? -1 : int(y / look::kMenuItemHeight);
    return i < 3 ? i : -1;
}

void SetMenuHighlight() {
    const int i = g_menuPressed >= 0 ? g_menuPressed : g_menuHover >= 0 ? g_menuHover : g_menuFocus;
    g_menuHighlight.IsVisible(i >= 0);
    if (i < 0) return;
    const float top = g_menuRect.top + look::kMenuPadY + float(i) * look::kMenuItemHeight;
    g_menuHighlight.Offset({ui::Snap(g_menuRect.left, g_mon.scale), ui::Snap(top, g_mon.scale), 0});
    g_menuHighlight.Brush().as<wuc::CompositionColorBrush>().Color(
        ui::ColorOf(i == g_menuPressed ? look::kMenuPressed : look::kMenuHover));
}

bool MenuMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_menu || !g_menuOpen) return false;
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        if (!GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi)) return false;
        const int at = MenuItemAt(g_menu->ToDip(pi.ptPixelLocation));
        if (msg == WM_POINTERDOWN) {
            g_menuPressed = at;
        } else if (msg == WM_POINTERUPDATE) {
            g_menuHover = pi.pointerType == PT_MOUSE ? at : -1;
        } else {
            const int pressed = std::exchange(g_menuPressed, -1);
            if (pressed >= 0 && pressed == at) {
                ChoosePower(pressed);
                return true;
            }
        }
        SetMenuHighlight();
        return true;
    }
    case WM_POINTERLEAVE:
        g_menuHover = -1;
        SetMenuHighlight();
        return false;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            CloseMenu(true);
            ui::Activate(g_layer->Hwnd());   // back to the pane
            return true;
        }
        if (wp == VK_UP) {
            g_menuFocus = g_menuFocus <= 0 ? 2 : g_menuFocus - 1;
        } else if (wp == VK_DOWN) {
            g_menuFocus = (g_menuFocus + 1) % 3;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_menuFocus >= 0) {
            ChoosePower(g_menuFocus);
            return true;
        }
        SetMenuHighlight();
        return true;
    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE) {
            if (ui::IsOurs(reinterpret_cast<HWND>(lp))) CloseMenu(true);   // a tap on the pane: just the menu
            else CloseCharms(true);                                         // a tap outside: everything [U]
        }
        return false;
    }
    return false;
}

int ItemAt(D2D1_POINT_2F p) {   // p: DIPs from the monitor's top-left
    const float x = p.x - PanelX();
    for (size_t i = 0; i < g_items.size(); ++i) {
        const D2D1_RECT_F& r = g_items[i].rect;
        if (x >= r.left && x < r.right && p.y >= r.top && p.y < r.bottom) return int(i);
    }
    return -1;
}

void Invoke(int i) {
    const auto invoke = g_items[size_t(i)].invoke;   // a copy: invoking may rebuild g_items
    invoke();
}

bool PaneMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_layer || !g_open) return false;
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        if (!GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi)) return false;
        const D2D1_POINT_2F p = g_layer->ToDip(pi.ptPixelLocation);
        const int at = ItemAt(p);
        if (msg == WM_POINTERDOWN) {
            g_pressed = at;
            g_downX = p.x;
            g_downY = p.y;
            if (at >= 0) ui::Press(g_items[size_t(at)].visual, true);
        } else if (msg == WM_POINTERUPDATE) {
            g_hover = pi.pointerType == PT_MOUSE ? at : -1;
        } else {
            const int pressed = std::exchange(g_pressed, -1);
            if (pressed >= 0) ui::Press(g_items[size_t(pressed)].visual, false);
            const float dx = p.x - g_downX, dy = p.y - g_downY;
            if (dx > look::kSwipeBackDip && dx > std::abs(dy)) {   // swiped back to the right
                CloseCharms(true);
                ui::RestoreForeground();
                return true;
            }
            if (pressed >= 0 && pressed == at) {
                SetHighlight();   // so the Power button doesn't stay pressed under its menu
                Invoke(pressed);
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
        if (wp == VK_ESCAPE || (wp == VK_BACK && g_page == Page::About)) {
            if (g_page == Page::About) {
                OpenPane(g_monitor, Page::Settings);
            } else {
                CloseCharms(true);
                ui::RestoreForeground();
            }
            return true;
        }
        const int n = int(g_items.size());
        if (wp == VK_UP || (wp == VK_TAB && GetKeyState(VK_SHIFT) < 0)) {
            g_focus = g_focus <= 0 ? n - 1 : g_focus - 1;
        } else if (wp == VK_DOWN || wp == VK_TAB) {
            g_focus = (g_focus + 1) % n;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            Invoke(g_focus);
            return true;
        }
        SetHighlight();
        return true;
    }
    case WM_ACTIVATE:   // a tap or click outside made something else active: close, and the tap goes through [U]
        g_paneActive = LOWORD(wp) != WA_INACTIVE;
        if (LOWORD(wp) == WA_INACTIVE && !ui::IsOurs(reinterpret_cast<HWND>(lp)) && !KeptForWindowsPanel()) CloseCharms(true);
        return false;
    }
    return false;
}
}   // namespace

void OpenPane(HMONITOR m, Page page) {
    CloseBar(true);   // the bar gives way to the pane
    if (!g_open) ui::RememberForeground();
    if (!g_layer) {
        g_layer = std::make_unique<ui::Layer>(0, PaneMessage);
        g_panel = ui::Compositor().CreateContainerVisual();
        g_layer->Root().Children().InsertAtTop(g_panel);
    }
    if (!g_foreground)
        g_foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnForeground, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
    ++g_generation;
    g_monitor = m;
    g_mon = ui::MonitorOf(m);
    g_page = page;
    g_focus = g_hover = g_pressed = -1;
    g_panel.Children().RemoveAll();
    g_items.clear();
    g_panel.Children().InsertAtTop(ui::Fill(look::kPaneWidth, g_mon.h, look::kPaneColor));
    if (page == Page::Settings) BuildSettings();
    else BuildAbout();
    g_highlight = ui::Fill(1, 1, look::kHover);   // laid over the items
    g_highlight.IsVisible(false);
    g_panel.Children().InsertAtTop(g_highlight);
    g_layer->Place(m, {PanelX(), 0, g_mon.w, g_mon.h});
    ui::JumpX(g_panel, PanelX() + motion::kPanelDip);
    const bool keyboard = g_layer->Show(true);
    g_paneActive = keyboard;   // its WM_ACTIVATE came before g_open, so PaneMessage skipped it
    RaiseEdges();
    ui::Move(g_panel, L"Offset.X", PanelX(), motion::kPanelMs);
    g_open = true;
    Log("pane: %s%s", page == Page::Settings ? "settings" : "about", keyboard ? "" : "; Windows refused it the keyboard");
}

void ClosePane(bool animate) {
    CloseMenu(animate);
    if (!g_open) return;
    g_open = false;
    g_paneActive = false;
    if (g_foreground) UnhookWinEvent(g_foreground);
    g_foreground = nullptr;
    g_windowsPanel = nullptr;
    g_awaitPanelUntil = 0;
    const unsigned generation = ++g_generation;
    if (!animate) {
        g_layer->Hide();
        return;
    }
    ui::Then([] { ui::Move(g_panel, L"Offset.X", PanelX() + motion::kPanelDip, motion::kPanelMs); },
             [generation] {
                 if (generation == g_generation) g_layer->Hide();   // not opened again meanwhile
             });
}

bool PaneOpen() { return g_open; }
bool PaneKept() { return g_open && KeptForWindowsPanel(); }

void OpenPowerMenu() {
    if (!g_open) return;
    if (!g_menu) {
        g_menu = std::make_unique<ui::Layer>(0, MenuMessage);
        g_menuPanel = ui::Compositor().CreateContainerVisual();
        g_menu->Root().Children().InsertAtTop(g_menuPanel);
    }
    ++g_menuGeneration;
    const float w = look::kMenuWidth, h = 2 * look::kMenuPadY + 3 * look::kMenuItemHeight;
    const float x = std::min(PanelX() + g_powerRect.left, g_mon.w - w - 8), y = g_powerRect.top - h - 8;
    g_menuRect = {x, y, x + w, y + h};
    g_menuPanel.Children().RemoveAll();
    const wuc::SpriteVisual body = ui::Sprite(w, h, g_mon.scale, [w, h](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w, h}, look::kMenuColor);
        for (int i = 0; i < 3; ++i) {
            const float top = look::kMenuPadY + float(i) * look::kMenuItemHeight;
            ui::Text(dc, kPowerNames[i], look::kMenuText, DWRITE_FONT_WEIGHT_NORMAL,
                     {look::kMenuPadX, top, w - look::kMenuPadX, top + look::kMenuItemHeight}, look::kMenuTextColor,
                     DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    });
    body.Offset({ui::Snap(x, g_mon.scale), ui::Snap(y, g_mon.scale), 0});
    g_menuPanel.Children().InsertAtTop(body);
    g_menuHighlight = ui::Fill(w, look::kMenuItemHeight, look::kMenuHover);
    g_menuHighlight.IsVisible(false);
    g_menuPanel.Children().InsertAtTop(g_menuHighlight);
    g_menuFocus = g_menuHover = g_menuPressed = -1;
    g_menu->Place(g_monitor, g_menuRect);
    g_menuPanel.StopAnimation(L"Offset.Y");
    g_menuPanel.Offset({0, motion::kPopupDip, 0});   // flies up into place
    ui::JumpOpacity(g_menuPanel, 0);
    g_menu->Show(true);
    RaiseEdges();
    ui::Move(g_menuPanel, L"Offset.Y", 0, motion::kPopupMs);
    ui::Fade(g_menuPanel, 1, motion::kPopupFadeMs);
    g_menuOpen = true;
    Log("pane: power menu");
}

void KeepPaneForWindowsPanel() {
    if (!g_open || !g_foreground) return;   // without the hook nothing could close the pane later
    g_windowsPanel = nullptr;
    g_awaitPanelUntil = GetTickCount64() + 3000;
}
