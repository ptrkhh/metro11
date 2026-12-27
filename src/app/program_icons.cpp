#include "program_icons.h"
#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "edges.h"
#include "icon_box.h"
#include "look.h"
#include "motion.h"
#include "tray_host.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr UINT_PTR kHoldTimer = 1, kTextTimer = 2, kDrawTimer = 3;   // on the box's window
constexpr UINT kTextMs = 500;             // the mouse rests on an icon for so long: its text
constexpr ULONGLONG kDrawMs = 250;        // at least so long between two drawings of a list that goes on changing
constexpr ULONGLONG kTouchedMs = 600;     // a little longer than TouchedLately's: that finger was ours
constexpr POINT kNowhere{LONG_MIN, LONG_MIN};

std::unique_ptr<ui::Layer> g_layer, g_text;   // the box; an icon's text, which input goes through
wuc::ContainerVisual g_panel{nullptr};        // the box's content, which fades
wuc::SpriteVisual g_highlight{nullptr};
bool g_open = false;
unsigned g_generation = 0;                    // so an old fade can't hide a newer opening
HMONITOR g_monitor = nullptr;
ui::Monitor g_mon{};
D2D1_RECT_F g_clock{};
float g_right = 0;
IconBox g_box;
std::vector<TrayIcon> g_icons;                // as drawn: the numbers below are into these
int g_focus = -1, g_hover = -1;
bool g_due = false;                           // the list has changed since
ULONGLONG g_drawnMs = 0;
POINT g_cursor = kNowhere;                    // the mouse, at its last message
POINT g_put = kNowhere;                       // where a click has put the cursor, until it moves
ULONGLONG g_touchMs = 0;                      // a finger's last message
DWORD g_clicked = 0;                          // the process whose icon was clicked last
bool g_clickedNow = false;                    // since the box opened

struct Press {
    UINT32 id;                                // the pointer that made it
    int on;                                   // the icon
    bool right;                               // with the right mouse button (or the pen's): for the menu
    POINT at;
    DWORD ms;
};
std::optional<Press> g_press;
struct Tapped {
    TrayIcon icon;
    DWORD ms;                                 // when it went down
};
std::optional<Tapped> g_tapped;               // the last tap, if the next one can make it a double one

bool Same(POINT a, POINT b) { return a.x == b.x && a.y == b.y; }
bool Same(const TrayIcon& a, const TrayIcon& b) { return a.window == b.window && a.id == b.id && a.guid == b.guid; }
int Count() { return int(g_icons.size()); }
bool TextShown() { return IsWindowVisible(g_text->Hwnd()) != FALSE; }

int At(POINT px) {
    const D2D1_POINT_2F p = g_layer->ToDip(px);
    return g_box.At(p.x, p.y, Count());
}

RECT CellPx(int i) {   // on the screen
    const D2D1_RECT_F c = g_box.Cell(i);
    const auto px = [](LONG from, float dip) { return from + std::lround(dip * g_mon.scale); };
    return {px(g_mon.px.left, c.left), px(g_mon.px.top, c.top), px(g_mon.px.left, c.right), px(g_mon.px.top, c.bottom)};
}

void HideText() {
    KillTimer(g_layer->Hwnd(), kTextTimer);
    g_text->Hide();
}

void ShowText() {   // of the icon under the mouse, above it
    std::wstring text = g_hover >= 0 && !g_press ? g_icons[size_t(g_hover)].tip : L"";
    text.erase(text.find_last_not_of(L" \r\n") + 1);
    if (text.empty()) {
        g_text->Hide();
        return;
    }
    const float padX = look::kIconTextPadX, padY = look::kIconTextPadY;
    const float w = std::min(std::ceil(ui::TextWidth(text, look::kIconText, DWRITE_FONT_WEIGHT_NORMAL)) + 2 * padX, look::kIconTextWidth);
    const float h = float(1 + std::count(text.begin(), text.end(), L'\n')) * look::kIconTextLine + 2 * padY;
    const wuc::SpriteVisual box = ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w + 1, h + 1}, look::kClockColor);   // to the end of its last pixels
        ui::Text(dc, text, look::kIconText, DWRITE_FONT_WEIGHT_NORMAL, {padX, padY, w - padX, h - padY}, look::kText);   // a line that is too long ends in "..."
    });
    const D2D1_RECT_F cell = g_box.Cell(g_hover);
    const auto size = box.Size();
    const float x = std::clamp((cell.left + cell.right - size.x) / 2, 0.0f, std::max(g_mon.w - size.x, 0.0f));
    const float left = ui::Snap(x, g_mon.scale), top = ui::Snap(std::max(cell.top - look::kIconTextGap - size.y, 0.0f), g_mon.scale);
    box.Offset({left, top, 0});
    g_text->Root().Children().RemoveAll();
    g_text->Root().Children().InsertAtTop(box);
    g_text->Place(g_monitor, {left, top, left + size.x, top + size.y});
    g_text->Show(false);
}

void ShowHighlight() {
    if (!g_highlight) return;
    const int i = g_press ? g_press->on : g_hover >= 0 ? g_hover : g_focus;
    g_highlight.IsVisible(i >= 0);
    if (i < 0) return;
    const D2D1_RECT_F c = g_box.Cell(i);
    const float s = g_mon.scale, x = ui::Snap(c.left, s), y = ui::Snap(c.top, s);
    g_highlight.Offset({x, y, 0});
    g_highlight.Size({ui::Snap(c.right, s) - x, ui::Snap(c.bottom, s) - y});
    g_highlight.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(g_press ? look::kPressed : look::kHover));
}

void Unpress();

bool Pressed() {   // an icon is. A press whose release never came ends here
    POINTER_INFO pi{};
    if (g_press && !(GetPointerInfo(g_press->id, &pi) && (pi.pointerFlags & POINTER_FLAG_INCONTACT))) Unpress();
    return g_press.has_value();
}

// By a timer, never at once: who ends a press may still use the icon's number.
void DrawSoon() {
    if (!g_due || Pressed()) return;   // Unpress asks again
    const ULONGLONG since = GetTickCount64() - g_drawnMs;
    SetTimer(g_layer->Hwnd(), kDrawTimer, since < kDrawMs ? UINT(kDrawMs - since) : 0, nullptr);
}

void Unpress() {
    KillTimer(g_layer->Hwnd(), kHoldTimer);
    g_press.reset();
    ShowHighlight();
    DrawSoon();
}

// In its own pixels, so sharp, unless that is too small or too large.
D2D1_RECT_F PictureBox(const Pixels& p, D2D1_RECT_F cell) {
    const float s = g_mon.scale;
    const int side = std::max(p.w, p.h);
    const bool own = side >= std::lround(look::kIconOwnLeast * s) && side <= std::lround(look::kIconOwnMost * s);
    const float fit = own ? 1 / s : look::kIconPicture / float(side), w = float(p.w) * fit, h = float(p.h) * fit;
    const float x = ui::Snap((cell.left + cell.right - w) / 2, s), y = ui::Snap((cell.top + cell.bottom - h) / 2, s);
    return {x, y, x + w, y + h};
}

// The box as of now. The mouse and the keyboard stay on their icons.
void Draw() {
    const TrayIcon focused = g_focus >= 0 ? g_icons[size_t(g_focus)] : TrayIcon{}, hovered = g_hover >= 0 ? g_icons[size_t(g_hover)] : TrayIcon{};
    g_due = false;
    g_drawnMs = GetTickCount64();
    g_icons = IconsNow();
    const IconBox was = std::exchange(g_box, PlaceIcons(Count(), g_clock, g_right));
    const float s = g_mon.scale;
    for (float* f : {&g_box.x, &g_box.y, &g_box.w, &g_box.h}) *f = ui::Snap(*f, s);

    std::vector<IconPlace> places;
    for (int i = 0; i < Count(); ++i) {
        const TrayIcon& icon = g_icons[size_t(i)];
        places.push_back({icon.window, icon.id, icon.guid, CellPx(i)});
    }
    SetIconPlaces(std::move(places));

    g_panel.Children().RemoveAll();
    g_highlight = nullptr;
    if (g_icons.empty()) {
        g_layer->Hide();
    } else {
        const wuc::SpriteVisual back = ui::Fill(g_box.w, g_box.h, look::kClockColor);
        g_highlight = ui::Fill(kIconCell, kIconCell, look::kHover);
        const wuc::SpriteVisual pictures = ui::Sprite(g_box.w, g_box.h, s, [](ID2D1DeviceContext* dc) {
            for (int i = 0; i < Count(); ++i) {
                const auto& picture = g_icons[size_t(i)].picture;
                if (!picture || picture->Empty()) continue;   // its cell is there all the same, with its text
                D2D1_RECT_F at = PictureBox(*picture, g_box.Cell(i));
                at = {at.left - g_box.x, at.top - g_box.y, at.right - g_box.x, at.bottom - g_box.y};
                ui::Bitmap(dc, *picture, at);
            }
        });
        back.Offset({g_box.x, g_box.y, 0});
        pictures.Offset({g_box.x, g_box.y, 0});
        for (const wuc::SpriteVisual& v : {back, g_highlight, pictures}) g_panel.Children().InsertAtTop(v);
    }

    const bool moved = g_box.x != was.x || g_box.y != was.y || g_box.w != was.w || g_box.h != was.h;
    if (moved && !g_icons.empty()) {
        g_layer->Place(g_monitor, {g_box.x, g_box.y, g_box.x + g_box.w, g_box.y + g_box.h});
        g_layer->Show(false);
        RaiseEdges();
    }

    const auto find = [](const TrayIcon& icon) {
        const auto it = std::find_if(g_icons.begin(), g_icons.end(), [&](const TrayIcon& i) { return Same(i, icon); });
        return it == g_icons.end() ? -1 : int(it - g_icons.begin());
    };
    if (g_focus >= 0) {
        const int now = find(focused);
        g_focus = now >= 0 ? now : std::min(g_focus, Count() - 1);
    }
    if (g_hover >= 0) {
        g_hover = At(g_cursor);
        const bool same = g_hover >= 0 && Same(g_icons[size_t(g_hover)], hovered);
        if (same && TextShown() && (moved || g_icons[size_t(g_hover)].tip != hovered.tip)) ShowText();
        else if (!same) HideText();
        if (!same && g_hover >= 0) SetTimer(g_layer->Hwnd(), kTextTimer, kTextMs, nullptr);
    }
    ShowHighlight();
}

// The icon is found anew: the list may have changed since it was drawn. If it has gone, nothing happens.
void Click(int i, IconClick how) {
    const TrayIcon& drawn = g_icons[size_t(i)];
    const std::vector<TrayIcon> now = IconsNow();
    const TrayIcon* const icon = FindIcon(now, drawn.window, drawn.id, drawn.guid);
    if (!icon) return;
    const RECT cell = CellPx(i);
    const POINT middle{(cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2};
    g_clicked = 0;
    g_clickedNow = true;
    GetWindowThreadProcessId(static_cast<HWND>(LongToHandle(LONG(icon->window))), &g_clicked);
    g_put = middle;
    ClickIcon(*icon, how, middle);
}

void OnHold() {   // pressed for kHoldMs, maybe. Lifting it then does nothing
    if (!Pressed()) return;
    const int on = g_press->on;
    Unpress();
    Click(on, IconClick::Menu);
}

void OnMouse(POINT at) {
    // After a click the cursor is where ClickIcon has put it, also a finger's: that isn't the mouse. Nor are the moves Windows
    // makes up while touch is in use.
    if (Same(at, g_put) || ui::CursorSuppressed()) return;
    g_put = kNowhere;
    const bool moved = !Same(at, std::exchange(g_cursor, at));
    if (const int on = At(at); on != g_hover) {
        HideText();
        g_hover = on;
        ShowHighlight();
    }
    if (moved && g_hover >= 0 && !g_press && !TextShown()) SetTimer(g_layer->Hwnd(), kTextTimer, kTextMs, nullptr);   // from its last move
}

void OnPointer(UINT msg, WPARAM wp) {
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const bool finger = pi.pointerType == PT_TOUCH || pi.pointerType == PT_PEN;
    const bool mine = g_press && g_press->id == id;
    if (info && pi.pointerType == PT_TOUCH) g_touchMs = GetTickCount64();
    switch (msg) {
    case WM_POINTERDOWN: {
        const bool right = !IS_POINTER_FIRSTBUTTON_WPARAM(wp);
        if (!info || (right && !IS_POINTER_SECONDBUTTON_WPARAM(wp))) return;   // the middle button does nothing
        KillTimer(g_layer->Hwnd(), kHoldTimer);   // two fingers hold nothing
        if (Pressed() && !mine) return;   // nor does a second finger
        Unpress();
        HideText();
        const int on = At(pi.ptPixelLocation);
        if (on < 0) return;
        g_press = {id, on, right, pi.ptPixelLocation, pi.dwTime};
        if (finger && !right) SetTimer(g_layer->Hwnd(), kHoldTimer, look::kHoldMs, nullptr);
        ShowHighlight();
        return;
    }
    case WM_POINTERUPDATE:
        if (!info) return;
        if (mine) {
            const float moved = std::hypot(float(pi.ptPixelLocation.x - g_press->at.x), float(pi.ptPixelLocation.y - g_press->at.y));
            if (moved >= look::kTapSlop * g_mon.scale) KillTimer(g_layer->Hwnd(), kHoldTimer);
            // No release of its own will come: it never came, or the mouse's button was let go while another is held.
            if (!(pi.pointerFlags & POINTER_FLAG_INCONTACT) ||
                (!finger && !(g_press->right ? IS_POINTER_SECONDBUTTON_WPARAM(wp) : IS_POINTER_FIRSTBUTTON_WPARAM(wp))))
                Unpress();
        }
        if (pi.pointerType == PT_MOUSE) OnMouse(pi.ptPixelLocation);
        return;
    case WM_POINTERUP: {
        if (!mine) return;
        const Press press = *g_press;
        Unpress();
        if (!info || IS_POINTER_CANCELED_WPARAM(wp) || At(pi.ptPixelLocation) != press.on) return;
        if (press.right) {
            Click(press.on, IconClick::Menu);
            return;
        }
        // As Explorer: the first tap is told at once, and the second one as a double one instead.
        const TrayIcon& icon = g_icons[size_t(press.on)];
        const bool second = g_tapped && Same(g_tapped->icon, icon) && press.ms - g_tapped->ms <= GetDoubleClickTime();
        g_tapped = second ? std::nullopt : std::optional(Tapped{icon, press.ms});
        Click(press.on, second ? IconClick::DoubleTap : IconClick::Tap);
        return;
    }
    default:   // WM_POINTERCAPTURECHANGED: its release won't come
        if (mine) Unpress();
    }
}

bool IconsMessage(UINT msg, WPARAM wp, LPARAM, LRESULT&) {   // that a press takes no foreground is Layer's
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        if (g_open) OnPointer(msg, wp);
        return true;   // also what does nothing, or Windows could make a click of it
    case WM_POINTERLEAVE:
        if (g_press && g_press->id == UINT32(GET_POINTERID_WPARAM(wp))) Unpress();   // Windows doesn't capture a pressed mouse for us: its release may never come
        HideText();
        g_hover = -1;
        g_cursor = kNowhere;
        ShowHighlight();
        return false;
    case WM_TIMER:
        KillTimer(g_layer->Hwnd(), wp);   // each is for once
        if (!g_open) return true;         // it was on its way as the box closed
        if (wp == kHoldTimer) OnHold();
        else if (wp == kTextTimer) ShowText();
        else if (wp == kDrawTimer && !Pressed()) Draw();   // pressed since: Unpress asks again
        return true;
    }
    return false;
}

void Rest() {   // nothing is pressed or pointed at any more
    Unpress();
    HideText();
    g_focus = g_hover = -1;
    g_cursor = kNowhere;
    g_tapped.reset();
    ShowHighlight();
}
}   // namespace

void WarmIcons() {
    if (g_layer) return;
    g_layer = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, IconsMessage);
    g_panel = ui::Compositor().CreateContainerVisual();
    g_layer->Root().Children().InsertAtTop(g_panel);
    g_text = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, nullptr);   // the last two: input goes through it
    SetLayeredWindowAttributes(g_text->Hwnd(), 0, 255, LWA_ALPHA);
}

void OpenIcons(HMONITOR m, D2D1_RECT_F clock, float right) {
    WarmIcons();
    Rest();
    g_clickedNow = false;
    ++g_generation;
    g_monitor = m;
    g_mon = ui::MonitorOf(m);
    g_clock = clock;
    g_right = right;
    g_icons.clear();
    g_box = {};
    if (!std::exchange(g_open, true)) ui::JumpOpacity(g_panel, 0);
    ui::Fade(g_panel, 1, motion::kFadeInMs);
    g_drawnMs = 0;
    IconsChanged();   // drawn in a moment, not now: a finger may be pulling the bar in, and 20 icons take some 3 ms
}

void CloseIcons(bool animate) {
    if (!g_layer) return;
    g_due = false;   // the next opening asks anyway
    Rest();
    KillTimer(g_layer->Hwnd(), kDrawTimer);
    g_open = false;
    const unsigned generation = ++g_generation;
    if (!animate) {
        g_layer->Hide();
        return;
    }
    ui::Then([] { ui::Fade(g_panel, 0, motion::kFadeOutMs); },
             [generation] {
                 if (generation == g_generation) g_layer->Hide();
             });
}

bool IconsShown() { return g_open && !g_icons.empty(); }

void IconsChanged() {
    if (!g_open) return;   // no other message comes before the next opening asks for the icons
    g_due = true;
    DrawSoon();
}

bool OnIcons(POINT c) {
    RECT box;
    return IconsShown() && GetWindowRect(g_layer->Hwnd(), &box) && PtInRect(&box, c);
}

bool IconClicked() { return g_clickedNow; }

bool IconsTouched() { return Pressed() || GetTickCount64() - g_touchMs < kTouchedMs; }

bool IconsKey(WPARAM key, bool repeat) {
    if (!IconsShown()) return false;
    if (g_focus < 0) {
        if (key != VK_LEFT) return false;
        g_focus = 0;
        ShowHighlight();
        return true;
    }
    // Beside the clock they go down, then to the right; above it to the right, then down.
    const int line = g_box.beside ? kIconRows : g_box.columns, place = g_focus % line, last = Count() - 1;
    const WPARAM back = g_box.beside ? VK_UP : VK_LEFT, on = g_box.beside ? VK_DOWN : VK_RIGHT;
    const WPARAM lineBack = g_box.beside ? VK_LEFT : VK_UP, lineOn = g_box.beside ? VK_RIGHT : VK_DOWN;
    const int was = g_focus;
    if (key == back) {
        if (place > 0) --g_focus;
    } else if (key == on) {
        if (place < line - 1 && g_focus < last) ++g_focus;
    } else if (key == lineBack) {
        if (g_focus >= line) g_focus -= line;
    } else if (key == lineOn) {
        if (g_focus / line < last / line) g_focus = std::min(g_focus + line, last);   // the last line may be shorter
    } else if (key == VK_RETURN || key == VK_SPACE) {
        if (!repeat) Click(g_focus, IconClick::Tap);
    } else {
        return false;
    }
    if (key == VK_RIGHT && g_focus == was) g_focus = -1;
    ShowHighlight();
    return true;
}

bool IconsMenuKey() {
    if (!IconsFocused()) return false;
    Click(g_focus, IconClick::Menu);
    return true;
}

bool IconsFocused() { return g_focus >= 0; }

// ponytail: only its own process: a menu or window that a helper process of the program's shows isn't known as its. Processes
// started by the clicked one could count too.
bool OfClickedProgram(HWND w) {
    DWORD process = 0;
    GetWindowThreadProcessId(w, &process);
    return process && process == g_clicked;
}

void IconsForeground(HWND w) {
    if (w && !ui::IsOurs(w) && !OfClickedProgram(w)) g_clicked = 0;
}
