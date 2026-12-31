#include "pane.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "actions.h"
#include "app.h"
#include "charms.h"
#include "edges.h"
#include "files.h"
#include "launch.h"
#include "look.h"
#include "menu.h"
#include "motion.h"
#include "pan_velocity.h"
#include "power.h"
#include "scroller.h"
#include "splash.h"
#include "start.h"
#include "start_background.h"
#include "start_palette.h"
#include "status.h"
#include "switcher.h"
#include "tile_color.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr wchar_t kReleases[] = L"https://github.com/ptrkhh/metro11/releases";

// By Page: its name for the log, and the least height it fits in, in DIPs. A screen that is lower at the Charms size gets the
// pane drawn smaller, by as much as it takes. Options scrolls instead [U]: this only keeps a few of its rows in sight.
constexpr struct {
    const char* name;
    float height;
} kPages[] = {{"settings", 518}, {"about", 260}, {"personalize", 612}, {"options", 400}};
constexpr float kScrollTop = look::kPaneTop + 48;   // below the title: what scrolls is cut off there
constexpr float kWheelVelocity = 500;   // DIP/s per notch of the mouse wheel: about two options [C]

struct Item {   // something to tap, click or reach with the keyboard
    D2D1_RECT_F rect;   // DIPs from the pane's top-left, with nothing scrolled
    std::function<void()> invoke;
    wuc::SpriteVisual visual{nullptr};
    bool scrolls = false;   // it is in g_content
};

struct Quick {   // a quick button of the Settings page
    Action action;
    wchar_t icon = 0;
    std::wstring value;   // under the icon
    bool operator==(const Quick&) const = default;
};

std::unique_ptr<ui::Layer> g_layer;
wuc::ContainerVisual g_panel{nullptr};   // the pane's content; its Offset.x slides it in and out
wuc::ContainerVisual g_content{nullptr};   // what scrolls, laid out from the pane's top-left too; null: this page has no such part
std::unique_ptr<Scroller> g_scroller;
wuc::SpriteVisual g_highlight{nullptr};
std::vector<Item> g_items;
std::array<Quick, 6> g_quick{{{Action::WiFi}, {Action::Volume}, {Action::Screen}, {Action::Project, glyph::kProject, L"Second screen"},
                              {Action::Power, glyph::kPower, L"Power"}, {Action::Language, glyph::kKeyboard}}};
size_t g_firstQuick = 0;   // its place in g_items; the others follow it
unsigned g_polls = 0;
Page g_page = Page::Settings;
bool g_open = false;
bool g_paneActive = false;   // the pane has the foreground (see OnForeground)
HMONITOR g_monitor = nullptr;
float g_size = 1;   // times Windows' scale: the Charms size, or less (kPages)
ui::Monitor g_mon{};   // at that size
int g_focus = -1, g_hover = -1, g_pressed = -1;   // an item, or -1
float g_downX = 0, g_downY = 0;
std::optional<UINT32> g_pointer;   // the pointer whose first button made the press
struct Pan {                 // g_pointer, if it is a finger or pen on the part that scrolls
    bool can = false;        // it is
    bool on = false;         // it has moved too far for a tap, up or down: it scrolls, and chooses nothing
    D2D1_POINT_2F at{};      // where it went down, or began to scroll
    float from = 0;          // the scroll then
    PanVelocity velocity;
} g_pan;
unsigned g_generation = 0;   // so an old close animation can't hide a newer opening
D2D1_RECT_F g_powerRect{};   // the Power button, in pane DIPs

HWINEVENTHOOK g_foreground = nullptr;   // installed while the pane is open
HWND g_windowsPanel = nullptr;          // Windows' panel, opened from the pane, once it took the foreground
uint64_t g_awaitPanelUntil = 0;         // a Windows panel was asked for: the next foreground window of Windows' own is it

bool KeptForWindowsPanel() { return g_windowsPanel || GetTickCount64() < g_awaitPanelUntil; }

bool IsFrom(HWND w, std::initializer_list<const wchar_t*> exes) {   // a window of a process with one of these names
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
    for (const wchar_t* e : exes)
        if (_wcsicmp(exe.c_str(), e) == 0) return true;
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
        if (!g_paneActive) CharmsLostForeground();
        return;
    }
    if (w == g_windowsPanel) return;
    if (IsWindowsPanel(w)) {   // the panel we asked for (or the next one of Windows', e.g. Quick Settings -> its Wi-Fi page)
        g_windowsPanel = w;
        g_awaitPanelUntil = 0;
        return;
    }
    CharmsLostForeground(); CloseStart(true);   // anything else: the user moved on (an app, the desktop, the taskbar)
}

float PanelX() { return ui::Snap(g_mon.w - look::kPaneWidth, g_mon.scale); }   // whole pixels, so the pane's text stays sharp

float Scrolled() { return g_content ? std::min(g_scroller->Position(), g_scroller->End()) : 0; }   // a new page's end counts at once
wuc::ContainerVisual Into(bool scrolls) { return scrolls ? g_content : g_panel; }

void SetHighlight() {
    const int i = g_pressed >= 0 ? g_pressed : g_hover >= 0 ? g_hover : g_focus;
    g_highlight.IsVisible(i >= 0);
    if (i < 0) return;
    if (const wuc::ContainerVisual on = Into(g_items[size_t(i)].scrolls); g_highlight.Parent() != on) {   // it scrolls along
        g_highlight.Parent().Children().Remove(g_highlight);
        on.Children().InsertAtTop(g_highlight);
    }
    const D2D1_RECT_F& r = g_items[size_t(i)].rect;
    g_highlight.Offset({ui::Snap(r.left, g_mon.scale), ui::Snap(r.top, g_mon.scale), 0});
    g_highlight.Size({r.right - r.left, r.bottom - r.top});
    g_highlight.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(i == g_pressed ? look::kPressed : look::kHover));
}

void Unpress() {
    g_pointer.reset();
    g_pan = {};
    if (const int i = std::exchange(g_pressed, -1); i >= 0) ui::Press(g_items[size_t(i)].visual, false);
    SetHighlight();
}

void AddText(const std::wstring& text, float size, DWRITE_FONT_WEIGHT weight, uint32_t argb, D2D1_RECT_F r) {
    const float w = r.right - r.left, h = r.bottom - r.top;
    const wuc::SpriteVisual v = ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::Text(dc, text, size, weight, {0, 0, w, h}, argb, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
    v.Offset({ui::Snap(r.left, g_mon.scale), ui::Snap(r.top, g_mon.scale), 0});
    Into(g_content != nullptr).Children().InsertAtTop(v);
}

void AddItem(D2D1_RECT_F r, std::function<void()> invoke, const ui::DrawFn& draw) {
    const wuc::SpriteVisual v = ui::Sprite(r.right - r.left, r.bottom - r.top, g_mon.scale, draw);
    v.Offset({ui::Snap(r.left, g_mon.scale), ui::Snap(r.top, g_mon.scale), 0});
    const bool scrolls = g_content != nullptr;
    Into(scrolls).Children().InsertAtTop(v);
    g_items.push_back({r, std::move(invoke), v, scrolls});
}

// A line of text across the pane that does something, like Windows 8.1's "Control Panel" or "PC info".
void AddLink(float y, const std::wstring& text, float size, std::function<void()> invoke) {
    const float left = look::kPanePad - 8, w = look::kPaneWidth - 2 * look::kPanePad + 16, h = look::kPaneItemHeight;
    AddItem({left, y, left + w, y + h}, std::move(invoke), [text, size, w, h](ID2D1DeviceContext* dc) {
        ui::Text(dc, text, size, DWRITE_FONT_WEIGHT_SEMI_LIGHT, {8, 0, w - 8, h}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
}

void ReadQuick(bool all) {   // into g_quick. Not `all`: only what Quick Settings' sliders change, the rest takes longer to ask for
    const auto set = [](size_t i, wchar_t icon, std::wstring value) {
        g_quick[i].icon = icon;
        g_quick[i].value = std::move(value);
    };
    const auto volume = GetVolume();
    set(1, volume && volume->muted ? glyph::kMute : glyph::kVolume, volume ? std::to_wstring(volume->percent) : L"No sound");
    const auto brightness = GetBrightness();
    set(2, glyph::kBrightness, brightness ? std::to_wstring(*brightness) : L"Screen");
    if (!all) return;
    const Network net = GetNetwork();
    set(0, NetworkGlyph(net), net.connected ? net.name : L"Not connected");
    const std::wstring language = InputLanguage(ui::PreviousForeground());
    set(5, glyph::kKeyboard, language.empty() ? L"Keyboard" : language);
}

// As Windows 8's they have no background of their own: only the highlight, while one is touched or pointed at.
void DrawQuick(ID2D1DeviceContext* dc, const Quick& q, float w, float h) {
    ui::Glyph(dc, q.icon, look::kQuickIcon, {0, 6, w, 40}, look::kText);
    ui::Text(dc, q.value, look::kQuickValue, DWRITE_FONT_WEIGHT_NORMAL, {4, 44, w - 4, h - 6}, look::kText,
             DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

void BuildSettings() {
    const float pad = look::kPanePad, top = look::kPaneTop, right = look::kPaneWidth - pad;
    const HMONITOR m = g_monitor;
    AddText(L"Settings", look::kPaneTitle, DWRITE_FONT_WEIGHT_LIGHT, look::kText, {pad, top, right, top + 40});
    AddText(L"Windows 8 mode", look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText, {pad, top + 40, right, top + 64});
    AddLink(top + 88, L"Personalize", look::kPaneItem, [m] { Do(Action::Personalize, m); });
    AddLink(top + 88 + look::kPaneItemHeight, L"Options", look::kPaneItem, [m] { Do(Action::Options, m); });
    AddLink(top + 88 + 2 * look::kPaneItemHeight, L"Exit Windows 8 mode", look::kPaneItem, [m] { Do(Action::ExitMode, m); });
    AddLink(top + 88 + 3 * look::kPaneItemHeight, L"About", look::kPaneItem, [m] { Do(Action::About, m); });

    // Six quick buttons above "Change PC settings".
    ReadQuick(true);
    g_firstQuick = g_items.size();
    const float linkTop = g_mon.h - look::kPaneBottom - look::kPaneItemHeight;
    const float qw = (look::kPaneWidth - 2 * pad - 2 * look::kQuickGap) / 3, qh = look::kQuickHeight;
    const float gridTop = linkTop - 16 - 2 * qh - look::kQuickGap;
    for (int i = 0; i < 6; ++i) {
        const float x = pad + float(i % 3) * (qw + look::kQuickGap), y = gridTop + float(i / 3) * (qh + look::kQuickGap);
        const Quick& q = g_quick[size_t(i)];
        if (q.action == Action::Power) g_powerRect = {x, y, x + qw, y + qh};
        AddItem({x, y, x + qw, y + qh}, [action = q.action, m] { Do(action, m); }, [&](ID2D1DeviceContext* dc) { DrawQuick(dc, q, qw, qh); });
    }
    AddLink(linkTop, L"Change PC settings", look::kPaneSubtitle, [m] { Do(Action::PcSettings, m); });
}

void AddPageTitle(const wchar_t* title) {   // with the arrow back to Settings before it
    const float pad = look::kPanePad, top = look::kPaneTop, right = look::kPaneWidth - pad;
    AddItem({pad - 12, top, pad + 28, top + 40}, [m = g_monitor] { OpenPane(m, Page::Settings); }, [](ID2D1DeviceContext* dc) {
        ui::Glyph(dc, glyph::kBack, 20, {0, 0, 40, 40}, look::kText);
    });
    AddText(title, look::kPaneTitle, DWRITE_FONT_WEIGHT_LIGHT, look::kText, {pad + 36, top, right, top + 40});
}

void BuildAbout() {
    const float pad = look::kPanePad, top = look::kPaneTop, right = look::kPaneWidth - pad;
    AddPageTitle(L"About");
    const float y = top + 72;
    AddText(L"metro11 " METRO11_VERSION, look::kPaneItem, DWRITE_FONT_WEIGHT_SEMI_LIGHT, look::kText, {pad, y, right, y + 32});
    AddText(L"Windows 8.1's touch UI on Windows 11.", look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText,
            {pad, y + 32, right, y + 56});
    AddLink(y + 72, L"Releases on GitHub", look::kPaneSubtitle, [] {
        ShellOpen(kReleases, L"the releases page");   // the user's browser
        CloseCharms(true);
    });
    AddText(L"Motion values from WinJS (MIT licence).", look::kPaneSmall, DWRITE_FONT_WEIGHT_NORMAL, look::kDimText,
            {pad, y + 124, right, y + 148});
}

// A frame `t` DIPs thick just inside a box of w x h.
void Frame(ID2D1DeviceContext* dc, float w, float h, float t, uint32_t argb) {
    ui::FillRect(dc, {0, 0, w, t}, argb);
    ui::FillRect(dc, {0, h - t, w, h}, argb);
    ui::FillRect(dc, {0, 0, t, h}, argb);
    ui::FillRect(dc, {w - t, 0, w, h}, argb);
}

void BuildPersonalize() {
    const float pad = look::kPanePad, top = look::kPaneTop, right = look::kPaneWidth - pad;
    const HMONITOR m = g_monitor;
    const Settings& s = CurrentSettings();
    AddPageTitle(L"Personalize");
    const float gap = 6, cell = std::floor((right - pad - 6 * gap) / 7);   // 7 to a row
    // One grid of the 25 schemes' colours. The chosen one is framed in white; a tap saves it and redraws Start.
    const auto grid = [&](float y, const std::wstring& label, bool accent) {
        AddText(label, look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, look::kText, {pad, y, right, y + 24});
        y += 32;
        for (int i = 0, n = 0; i < 25; ++i) {
            const uint32_t c = accent ? kStartSchemes[i].accent : kStartSchemes[i].background;
            if (accent && i > 0 && c == kStartSchemes[i - 1].accent) continue;   // neighbours that share an accent: one swatch
            const bool chosen = c == (accent ? s.startAccent : s.startBackground);
            const float x = pad + float(n % 7) * (cell + gap), cy = y + float(n / 7) * (cell + gap);
            ++n;
            AddItem({x, cy, x + cell, cy + cell}, [m, c, accent] {
                ChangeSettings([c, accent](Settings& t) { (accent ? t.startAccent : t.startBackground) = c; });
                RedrawStart();
                OpenPane(m, Page::Personalize);   // redraw the page: the frame moves
            }, [c, chosen, cell, background = s.startBackground](ID2D1DeviceContext* dc) {
                ui::FillRect(dc, {0, 0, cell, cell}, c);
                if (chosen) Frame(dc, cell, cell, 2, look::kText);
                else if (c == background) Frame(dc, cell, cell, 1, look::kDimText);   // the pane's own colour: else a hole in the grid
            });
        }
        return y + 4 * cell + 3 * gap;
    };
    float y = grid(top + 72, L"Background colour", false);
    y = grid(y + 24, L"Accent colour", true);
    const bool on = s.startWallpaper;
    const float w = right - pad + 16;
    AddItem({pad - 8, y + 24, pad - 8 + w, y + 24 + 2 * look::kPaneItemHeight}, [m, on] {
        ChangeSettings([on](Settings& t) { t.startWallpaper = !on; });
        if (!on) ReloadStartWallpaper();
        RedrawStart();
        OpenPane(m, Page::Personalize);
    }, [on, w](ID2D1DeviceContext* dc) {   // the label, and an 8.1-style switch under it
        ui::Text(dc, L"Show my desktop background on Start", look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL,
                 {8, 0, w - 8, 36}, look::kText, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        ui::FillRect(dc, {8, 44, 52, 64}, on ? look::kText : look::kDimText);
        ui::FillRect(dc, {on ? 40.0f : 8.0f, 42, on ? 52.0f : 20.0f, 66}, 0xFF000000);   // the thumb, black as Windows 8.1's
        ui::Text(dc, on ? L"On" : L"Off", look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, {64, 40, w - 8, 68}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
}

// What the tray menu has too: app.cpp has the lists, and does the work. Where the screen is too low for all of it, it scrolls,
// below the title.
void BuildOptions() {
    const float pad = look::kPanePad, gap = look::kQuickGap, h = look::kPaneItemHeight;
    const std::vector<Option> options = Options();
    const float rows = float(options.size() + 1), top = look::kPaneTop + 72, end = h + look::kPaneBottom;   // `end`: Quit's part
    const float apart = std::clamp(8 + (g_mon.h - top - rows * (32 + h + 8) - end) / (rows + 1), 8.0f, 24.0f);   // closer together on a low screen
    const uint32_t accent = CurrentSettings().startAccent;
    AddPageTitle(L"Options");
    const wuc::Compositor c = ui::Compositor();
    const wuc::ContainerVisual window = c.CreateContainerVisual();
    window.Size({look::kPaneWidth, g_mon.h});
    window.Clip(c.CreateInsetClip(0, kScrollTop, 0, 0));
    g_panel.Children().InsertAtTop(window);
    g_content = c.CreateContainerVisual();
    window.Children().InsertAtTop(g_content);
    float y = top;
    const auto row = [&](const wchar_t* name, const std::vector<Choice>& choices) {   // side by side under their name
        AddText(name, look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, look::kText, {pad, y, look::kPaneWidth - pad, y + 24});
        y += 32;
        const float n = float(choices.size()), w = (look::kPaneWidth - 2 * pad - (n - 1) * gap) / n;
        float x = pad;
        for (const Choice& c : choices) {
            AddItem({x, y, x + w, y + h}, c.choose, [&](ID2D1DeviceContext* dc) {
                ui::FillRect(dc, {0, 0, w, h}, c.chosen ? accent : look::kButtonColor);
                if (c.chosen) Frame(dc, w, h, 2, look::kText);   // the accent can be the pane's colour, or close to it
                ui::Text(dc, c.name, look::kPaneSubtitle, DWRITE_FONT_WEIGHT_NORMAL, {0, 0, w, h}, c.chosen ? ButtonTextColor(accent) : look::kText,
                         DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            });
            x += w + gap;
        }
        y += h + apart;
    };
    for (const Option& o : options) row(o.name, o.choices);
    row(L"Start layout", {{.name = L"Export", .choose = ExportToFile}, {.name = L"Import", .choose = ImportFromFile}});
    AddLink(std::max(y, g_mon.h - end), L"Quit metro11", look::kPaneSubtitle, QuitNow);
    g_scroller->SetEnd(y + end - g_mon.h);
    g_scroller->ScrollTo(Scrolled());   // where it was before a choice, unless that made it shorter
    g_scroller->Carry(g_content, g_mon.scale, L"Offset.Y");
}

int ItemAt(D2D1_POINT_2F p) {   // p: DIPs from the monitor's top-left
    const float x = p.x - PanelX();
    for (size_t i = 0; i < g_items.size(); ++i) {
        const auto& [r, invoke, visual, scrolls] = g_items[i];
        if (scrolls && p.y < kScrollTop) continue;   // gone below the title
        const float y = scrolls ? p.y + Scrolled() : p.y;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return int(i);
    }
    return -1;
}

void Invoke(int i) {
    const auto invoke = g_items[size_t(i)].invoke;   // a copy: invoking may rebuild g_items
    invoke();
}

void ShowFocus() {   // the keyboard's item is in sight, with its option's name above it
    const Item& on = g_items[size_t(g_focus)];
    if (on.scrolls) g_scroller->ScrollTo(std::clamp(Scrolled(), on.rect.bottom + look::kPaneBottom - g_mon.h, on.rect.top - look::kPaneTop - 104));
}

void PanTo(D2D1_POINT_2F p, DWORD ms) {
    g_pan.velocity.Add(p.y, ms);
    if (!g_pan.on) {
        const float dx = std::abs(p.x - g_pan.at.x), dy = std::abs(p.y - g_pan.at.y);
        if (std::hypot(dx, dy) < look::kTapSlop) return;
        if (dx > dy) {   // sideways: it may be closing the pane
            g_pan = {};
            return;
        }
        g_pan.on = true;
        g_pan.at = p;   // from here, so the page doesn't jump by the slop
        if (const int i = std::exchange(g_pressed, -1); i >= 0) ui::Press(g_items[size_t(i)].visual, false);
        g_focus = -1;   // Enter must not choose what has gone from the screen
    }
    g_scroller->ScrollTo(g_pan.from - (p.y - g_pan.at.y));
}

void OnWheel(int delta) {
    if (g_pointer || (delta > 0 ? Scrolled() <= 0 : Scrolled() >= g_scroller->End())) return;
    g_focus = g_hover = -1;
    if (delta % WHEEL_DELTA == 0) g_scroller->ScrollBy(-float(delta / WHEEL_DELTA) * kWheelVelocity);
    else g_scroller->ScrollStep(-float(delta) * look::kTouchpadDip);   // a touchpad's fine steps
    SetHighlight();
}

bool PaneMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_layer || !g_open) return false;
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        const bool info = GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi) != FALSE;
        if (!info && msg != WM_POINTERUP) return false;   // a release still unpresses
        const D2D1_POINT_2F p = info ? g_layer->ToDip(pi.ptPixelLocation) : D2D1_POINT_2F{};
        const int at = ItemAt(p);
        const UINT32 id = GET_POINTERID_WPARAM(wp);
        if (msg == WM_POINTERDOWN) {
            POINTER_INFO old{};
            if (!IS_POINTER_FIRSTBUTTON_WPARAM(wp)) return true;   // a right or middle click invokes nothing
            // nor does a second finger; a release that never came doesn't block the next press
            if (g_pointer && g_pointer != id && GetPointerInfo(*g_pointer, &old) && (old.pointerFlags & POINTER_FLAG_INCONTACT))
                return true;
            Unpress();
            g_pointer = id;
            g_pressed = at;
            g_downX = p.x;
            g_downY = p.y;
            if (g_content && g_scroller->End() > 0 && pi.pointerType != PT_MOUSE && p.x >= PanelX() && p.y >= kScrollTop) {   // the mouse doesn't drag it
                if (GetTickCount64() - g_scroller->MovedMs() < 100) g_pressed = -1;   // this press only stops it: what the user saw there has moved on
                g_pan = {.can = true, .at = p, .from = Scrolled()};
                g_pan.velocity.Add(p.y, pi.dwTime);
                g_scroller->ScrollTo(g_pan.from);
            }
            if (g_pressed >= 0) ui::Press(g_items[size_t(g_pressed)].visual, true);
        } else if (msg == WM_POINTERUPDATE) {
            // the first button let go while another is held: no release of its own will come
            if (g_pointer == id && !IS_POINTER_FIRSTBUTTON_WPARAM(wp)) Unpress();
            if (g_pointer == id && g_pan.can) PanTo(p, pi.dwTime);
            g_hover = pi.pointerType == PT_MOUSE ? at : -1;
        } else {
            if (g_pointer != id) return true;
            const bool canceled = !info || IS_POINTER_CANCELED_WPARAM(wp);
            if (g_pan.can && !canceled) PanTo(p, pi.dwTime);   // it can lift past the slop with no update having reported it
            const int pressed = g_pressed;
            const Pan pan = g_pan;
            Unpress();   // so the Power button doesn't stay pressed under its menu
            if (canceled) return true;
            if (pan.on) {   // the fling; a finger that stopped before lifting has none
                g_scroller->ScrollBy(-pan.velocity.Velocity());
                return true;
            }
            const float dx = p.x - g_downX, dy = p.y - g_downY;
            if (dx > look::kSwipeBackDip && dx > std::abs(dy)) {   // swiped back to the right
                CloseCharms(true);
                ui::RestoreForeground();
                return true;
            }
            if (pressed >= 0 && pressed == at) {
                Invoke(pressed);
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
    case WM_POINTERWHEEL:
    case WM_MOUSEWHEEL:
        if (!g_content) return false;
        OnWheel(GET_WHEEL_DELTA_WPARAM(wp));
        return true;
    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE || (wp == VK_BACK && g_page != Page::Settings)) {
            if (g_page != Page::Settings) {
                OpenPane(g_monitor, Page::Settings);
            } else {
                CloseCharms(true);
                ui::RestoreForeground();
            }
            return true;
        }
        const int n = int(g_items.size());
        if (wp == VK_UP || wp == VK_LEFT || (wp == VK_TAB && GetKeyState(VK_SHIFT) < 0)) {
            g_focus = g_focus <= 0 ? n - 1 : g_focus - 1;
        } else if (wp == VK_DOWN || wp == VK_RIGHT || wp == VK_TAB) {
            g_focus = (g_focus + 1) % n;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            Invoke(g_focus);
            return true;
        }
        if (g_focus >= 0) ShowFocus();
        SetHighlight();
        return true;
    }
    case WM_ACTIVATE:   // a tap or click outside made something else active: close, and the tap goes through [U]
        g_paneActive = LOWORD(wp) != WA_INACTIVE;
        if (LOWORD(wp) == WA_INACTIVE && !ui::IsOurs(reinterpret_cast<HWND>(lp)) && !KeptForWindowsPanel()) CharmsLostForeground();
        return false;
    }
    return false;
}
}   // namespace

void OpenPane(HMONITOR m, Page page) {
    const bool redraw = g_open && page == g_page && m == g_monitor;   // what it shows has changed
    CloseBar(true);   // the bar gives way to the pane
    if (!g_open) ui::RememberForeground();
    if (!g_layer) {
        g_layer = std::make_unique<ui::Layer>(0, PaneMessage);
        g_scroller = std::make_unique<Scroller>([] {   // what the mouse is on moves away; its next move says what is there now
            if (g_open && std::exchange(g_hover, -1) >= 0) SetHighlight();
        });
        g_panel = ui::Compositor().CreateContainerVisual();
        g_layer->Root().Children().InsertAtTop(g_panel);
    }
    if (!g_foreground)
        g_foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnForeground, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
    ++g_generation;
    g_monitor = m;
    g_size = std::min(ui::UiScale(), ui::MonitorOf(m, 1).h / kPages[int(page)].height);
    const float was = std::exchange(g_mon, ui::MonitorOf(m, g_size)).scale;
    g_page = page;
    if (!redraw) {   // a redraw has the same items: the keyboard and the scroll keep their place
        g_focus = -1;
        g_scroller->ScrollHome();
    }
    g_hover = g_pressed = -1;
    g_pointer.reset();   // the items are made anew
    g_pan = {};
    g_panel.Children().RemoveAll();
    g_content = nullptr;
    g_items.clear();
    g_panel.Children().InsertAtTop(ui::Fill(look::kPaneWidth, g_mon.h, CurrentSettings().startBackground));
    if (page == Page::Settings) BuildSettings();
    else if (page == Page::About) BuildAbout();
    else if (page == Page::Personalize) BuildPersonalize();
    else BuildOptions();
    g_highlight = ui::Fill(1, 1, look::kHover);   // laid over the items
    g_panel.Children().InsertAtTop(g_highlight);
    SetHighlight();
    g_layer->Place(m, {PanelX(), 0, g_mon.w, g_mon.h}, g_size);
    if (!redraw) ui::JumpX(g_panel, PanelX() + motion::kPanelDip);
    else if (g_mon.scale != was) ui::JumpX(g_panel, PanelX());
    const bool keyboard = g_layer->Show(true);
    g_paneActive = keyboard;   // its WM_ACTIVATE came before g_open, so PaneMessage skipped it
    CloseSwitcher(true);
    RaiseEdges();
    if (!redraw) ui::Move(g_panel, L"Offset.X", PanelX(), motion::kPanelMs);
    g_open = true;
    Log("pane: %s%s", kPages[int(page)].name, keyboard ? "" : "; Windows refused it the keyboard");
}

void RedrawPane() {
    if (!g_open) return;
    g_layer->Show(false);   // at once: Start, laid out anew, lies over it
    OpenPane(g_monitor, g_page);
}

void PollPane() {
    if (!g_open || g_page != Page::Settings) return;
    const auto was = g_quick;
    ReadQuick(++g_polls % 20 == 0);
    for (size_t i = 0; i < g_quick.size(); ++i) {
        if (g_quick[i] == was[i]) continue;
        const Item& item = g_items[g_firstQuick + i];   // only its picture: opening the page anew would take the foreground from Windows' panel
        const float w = item.rect.right - item.rect.left, h = item.rect.bottom - item.rect.top;
        item.visual.Brush(ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) { DrawQuick(dc, g_quick[i], w, h); }).Brush());
    }
}

void ClosePane(bool animate) {
    CloseMenu(animate);
    if (!g_open) {
        if (!animate && g_layer) {   // it may still be sliding out
            ++g_generation;
            g_layer->Hide();
        }
        return;
    }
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
bool PaneTakeForeground() { return g_open && ui::Activate(g_layer->Hwnd()); }
bool PaneKept() { return g_open && KeptForWindowsPanel(); }
bool IsWindowsPanel(HWND w) { return IsFrom(w, {L"ShellHost.exe", L"ShellExperienceHost.exe", L"TextInputHost.exe"}); }
bool IsSearchWindow(HWND w) { return IsFrom(w, {L"SearchHost.exe"}); }
bool IsClickToDo(HWND w) { return IsFrom(w, {L"ClickToDo.exe"}); }
bool IsWindowsStart(HWND w) { return IsFrom(w, {L"StartMenuExperienceHost.exe"}); }

void OpenPowerMenu() {
    if (!g_open) return;
    const HWND window = g_layer->Hwnd();
    const D2D1_RECT_F anchor{PanelX() + g_powerRect.left, g_powerRect.top, PanelX() + g_powerRect.right, g_powerRect.bottom};
    OpenMenu(g_monitor, g_size, anchor, false, PowerMenu(window), window, CharmsLostForeground);
}

void KeepPaneForWindowsPanel() {
    if (!g_open || !g_foreground) return;   // without the hook nothing could close the pane later
    g_windowsPanel = nullptr;
    g_awaitPanelUntil = GetTickCount64() + 3000;
}
