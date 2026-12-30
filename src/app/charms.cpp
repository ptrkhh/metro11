#include "charms.h"
#include <shlwapi.h>
#include <winrt/Windows.System.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include "actions.h"
#include "app.h"
#include "charms_layout.h"
#include "corners.h"
#include "edges.h"
#include "files.h"
#include "look.h"
#include "motion.h"
#include "network_speed.h"
#include "pane.h"
#include "program_icons.h"
#include "splash.h"
#include "status.h"
#include "switcher.h"
#include "ui.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;
using Clock = std::chrono::steady_clock;

enum class State { Hidden, Hint, Tracking, Open };
constexpr struct {
    Action action;
    const wchar_t* name;
    wchar_t icon;   // 0: our logo
} kCharms[kCharmCount] = {{Action::Search, L"Search", glyph::kSearch},
                          {Action::Notifications, L"Notifications", glyph::kNotifications},
                          {Action::Start, L"Start", 0},
                          {Action::TouchKeyboard, L"Keyboard", glyph::kKeyboard},
                          {Action::Settings, L"Settings", glyph::kSettings}};
constexpr UINT_PTR kHoldTimer = 1;   // on the bar, while a press on Start may become a hold
constexpr double kSpeedMs = 1000, kSpeedHiddenMs = 5000, kSpeedAgainMs = 500;   // from one count of the network's bytes to the next: with the clock box, without it, while there is no speed yet [C]
constexpr ULONGLONG kStayMs = 2000, kLeftMs = 500;   // how long the clock and the icons stay after the mouse has left the bar; and them [C]

State g_state = State::Hidden;
bool g_byMouse = false;   // opened from a corner: closes when the mouse leaves it
bool g_barActive = false;   // the bar has the foreground (Windows refuses it while its Start or Search is open)
HMONITOR g_monitor = nullptr;
ui::Monitor g_mon{};
int g_focus = -1, g_hover = -1, g_pressed = -1;   // a charm, or -1
float g_downX = 0, g_downY = 0;                   // where the press on the bar began
std::optional<UINT32> g_pointer;                  // the pointer whose first button made it
unsigned g_generation = 0, g_clockGeneration = 0;   // so an old close animation can't hide a newer opening: the bar's; the clock box's
ULONGLONG g_stayUntil = 0;                        // the bar has gone and the clock and the icons are still there, until then; 0: they aren't

std::unique_ptr<ui::Layer> g_bar, g_clock;
wuc::ContainerVisual g_panel{nullptr};   // the bar's content; its Offset.x slides it in and out
wuc::SpriteVisual g_background{nullptr}, g_highlight{nullptr};
std::array<wuc::SpriteVisual, kCharmCount> g_icons{nullptr, nullptr, nullptr, nullptr, nullptr};
std::array<wuc::SpriteVisual, kCharmCount> g_labels{nullptr, nullptr, nullptr, nullptr, nullptr};
wuc::ContainerVisual g_clockPanel{nullptr};

GUID g_adapter{};   // the connection's; all 0: none
struct Count {
    GUID adapter{};
    std::optional<uint64_t> bytes;
    Clock::time_point at;
} g_count;                            // the last one
bool g_counting = false;              // the next one is on its way
std::wstring g_speedText;             // from the one before the last to the last; empty: not known
wuc::SpriteVisual g_speed{nullptr};   // it, in the clock box
D2D1_POINT_2F g_speedAt{};

float RestX() { return ui::Snap(g_mon.w - look::kBarWidth, g_mon.scale); }   // the panel's x with the bar fully in; whole pixels, so the charms stay sharp
float OutX() { return g_mon.w; }                      // ... and fully out
// From charm to charm: closer together on a low screen, so that all five fit and the mouse's hint, which is as high as they are,
// leaves the right corners free: a click on a maximized window's X reaches the app.
float Pitch() { return std::min(look::kCharmPitch, (g_mon.h - 2 * look::kCharmsFree / ui::UiScale()) / kCharmCount); }

double MsSince(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

wchar_t BatteryGlyph(const Battery& b) {
    const int tenth = b.percent / 10;
    if (tenth >= 10) return b.plugged ? glyph::kChargingFull : glyph::kBatteryFull;
    if (b.plugged && tenth == 9) return glyph::kCharging9;   // not beside the others
    return wchar_t((b.plugged ? glyph::kCharging0 : glyph::kBattery0) + tenth);
}

// Whether Windows has Click to Do. Looked up once, by WarmCharms: that can take 30 ms, too long under a finger.
bool HasClickToDo() {
    static const bool has = [] {
        DWORD size = 0;   // its app, not its command: a Store app has none
        return SUCCEEDED(AssocQueryStringW(ASSOCF_IS_PROTOCOL, ASSOCSTR_APPID, L"ms-clicktodo", nullptr, nullptr, &size));
    }();
    return has;
}

void SetHighlight() {
    const int i = g_pressed >= 0 ? g_pressed : g_hover >= 0 ? g_hover : IconsFocused() ? -1 : g_focus;
    g_highlight.IsVisible(i >= 0);
    if (i < 0) return;
    const float top = CharmCenterY(i, g_mon.h, Pitch()) - Pitch() / 2;
    g_highlight.Offset({0, ui::Snap(top, g_mon.scale), 0});
    g_highlight.Brush().as<wuc::CompositionColorBrush>().Color(ui::ColorOf(i == g_pressed ? look::kPressed : look::kHover));
}

void Unpress() {
    KillTimer(g_bar->Hwnd(), kHoldTimer);
    g_pointer.reset();
    g_pressed = -1;
    SetHighlight();
}

void Solid(float opacity) {   // the bar's black and its labels: 0 for the mouse hint, which shows only the icons
    ui::JumpOpacity(g_background, opacity);
    for (const auto& label : g_labels) ui::JumpOpacity(label, opacity);
}

bool BarMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT& result);

void Create() {
    g_bar = std::make_unique<ui::Layer>(0, BarMessage);
    g_clock = std::make_unique<ui::Layer>(WS_EX_NOACTIVATE, nullptr);
    g_panel = ui::Compositor().CreateContainerVisual();
    g_bar->Root().Children().InsertAtTop(g_panel);
    g_background = ui::Fill(look::kBarWidth, 1, look::kBarColor);
    g_panel.Children().InsertAtTop(g_background);
    g_highlight = ui::Fill(look::kBarWidth, look::kCharmPitch, look::kHover);
    g_panel.Children().InsertAtTop(g_highlight);
    g_clockPanel = ui::Compositor().CreateContainerVisual();
    g_clock->Root().Children().InsertAtTop(g_clockPanel);
}

// The bar's visuals for monitor m, still hidden. The charms are drawn on every opening, so a replaced graphics device
// or a DPI change never leaves them blank.
void Prepare(HMONITOR m) {
    if (!g_bar) Create();
    g_monitor = m;
    g_mon = ui::MonitorOf(m);
    for (int i = 0; i < kCharmCount; ++i) {
        if (g_icons[i]) g_panel.Children().Remove(g_icons[i]);
        if (g_labels[i]) g_panel.Children().Remove(g_labels[i]);
        g_icons[i] = ui::Sprite(look::kBarWidth, look::kCharmIconBox, g_mon.scale, [i](ID2D1DeviceContext* dc) {
            const D2D1_RECT_F box{0, 0, look::kBarWidth, look::kCharmIconBox};
            if (kCharms[i].icon) ui::Glyph(dc, kCharms[i].icon, look::kCharmIcon, box, look::kText);
            else ui::StartLogo(dc, box, look::kCharmIcon, look::kText);
        });
        g_labels[i] = ui::Sprite(look::kBarWidth, look::kCharmLabelBox, g_mon.scale, [i](ID2D1DeviceContext* dc) {
            ui::Text(dc, kCharms[i].name, look::kCharmLabel, DWRITE_FONT_WEIGHT_NORMAL,
                     {0, 0, look::kBarWidth, look::kCharmLabelBox}, look::kText, DWRITE_TEXT_ALIGNMENT_CENTER);
        });
        g_panel.Children().InsertAtTop(g_icons[i]);
        g_panel.Children().InsertAtTop(g_labels[i]);
    }
    // Below a pitch of 68 the icon and the label move towards each other, so that neither reaches into the next charm.
    const float iconTop = std::max(look::kCharmIconTop, -Pitch() / 2), labelTop = std::min(look::kCharmLabelTop, Pitch() / 2 - look::kCharmLabelBox);
    for (int i = 0; i < kCharmCount; ++i) {
        const float center = CharmCenterY(i, g_mon.h, Pitch());
        g_icons[i].Offset({0, ui::Snap(center + iconTop, g_mon.scale), 0});
        g_labels[i].Offset({0, ui::Snap(center + labelTop, g_mon.scale), 0});
    }
    g_background.Size({look::kBarWidth, g_mon.h});
    g_highlight.Size({look::kBarWidth, Pitch()});
    g_focus = g_hover = -1;
    Unpress();
}

void DrawSpeed() {   // below the network's symbol, instead of the one before
    if (g_speed) g_clockPanel.Children().Remove(g_speed);
    g_speed = nullptr;
    if (!CurrentSettings().clockNumbers || g_speedText.empty() || g_count.adapter != g_adapter) return;
    const float w = 2 * look::kClockPadX + look::kClockIcon, h = 16;   // around the symbol's middle
    g_speed = ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::Text(dc, g_speedText, look::kClockNumber, DWRITE_FONT_WEIGHT_NORMAL, {0, 0, w, h}, look::kText, DWRITE_TEXT_ALIGNMENT_CENTER,
                 DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    });
    g_speed.Offset({g_speedAt.x, g_speedAt.y, 0});
    g_clockPanel.Children().InsertAtTop(g_speed);
}

// The clock box as of now, at the bottom-left of g_monitor, still hidden. Returns where.
D2D1_RECT_F PrepareClock() {
    g_clockPanel.Children().RemoveAll();
    const std::wstring time = TimeText(), day = DayText(), date = DateText();
    const Network net = GetNetwork();
    const Battery battery = GetBattery();
    const float timeW = ui::TextWidth(time, look::kClockTime, DWRITE_FONT_WEIGHT_LIGHT);
    const float dateW = std::max(ui::TextWidth(day, look::kClockDate, DWRITE_FONT_WEIGHT_LIGHT),
                                 ui::TextWidth(date, look::kClockDate, DWRITE_FONT_WEIGHT_LIGHT));
    const float pad = look::kClockPadX, gap = look::kClockGap, h = look::kClockHeight, icon = look::kClockIcon;
    const bool numbers = CurrentSettings().clockNumbers, number = battery.present && numbers;   // below the battery; the two symbols make room for it
    const float w = pad + icon + gap + timeW + gap + dateW + pad, middle = h / 2 - (number ? 7.0f : 0.0f);
    // ponytail: drawn when the bar opens, not ticking while it's open (that's seconds)
    const wuc::SpriteVisual box = ui::Sprite(w, h, g_mon.scale, [&](ID2D1DeviceContext* dc) {
        ui::FillRect(dc, {0, 0, w, h}, look::kClockColor);
        float x = pad;
        ui::Glyph(dc, NetworkGlyph(net), icon, {x, middle - 36, x + icon, middle - 4}, net.connected ? look::kText : look::kDimText);
        if (battery.present)
            ui::Glyph(dc, BatteryGlyph(battery), icon, {x, middle + 4, x + icon, middle + 36}, look::kText);
        if (number)   // "100%" is a little wider than the battery
            ui::Text(dc, std::to_wstring(battery.percent) + L"%", look::kClockNumber, DWRITE_FONT_WEIGHT_NORMAL,
                     {x - 10, middle + 27, x + icon + 10, middle + 43}, look::kText, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        x += icon + gap;
        ui::Text(dc, time, look::kClockTime, DWRITE_FONT_WEIGHT_LIGHT, {x, -look::kClockTimeUp, x + timeW, h - look::kClockTimeUp}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        x += timeW + gap;
        ui::Text(dc, day, look::kClockDate, DWRITE_FONT_WEIGHT_LIGHT, {x, 0, x + dateW, h / 2}, look::kText,
                 DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_FAR);
        ui::Text(dc, date, look::kClockDate, DWRITE_FONT_WEIGHT_LIGHT, {x, h / 2, x + dateW, h}, look::kText);
    });
    const float left = ui::Snap(look::kClockLeft, g_mon.scale);
    const float top = ui::Snap(g_mon.h - look::kClockBottom - h, g_mon.scale);
    box.Offset({left, top, 0});
    g_clockPanel.Children().InsertAtTop(box);
    g_adapter = net.adapter;
    g_speed = nullptr;
    g_speedAt = {left, ui::Snap(top + middle - 11, g_mon.scale)};
    DrawSpeed();
    const D2D1_RECT_F at{left, top, left + box.Size().x, top + box.Size().y};
    g_clock->Place(g_monitor, at);
    return at;
}

bool ClockShown() { return g_state == State::Open || g_state == State::Tracking || g_stayUntil; }

// Every ~50 ms. Counts the network's bytes all the time the option is on, so that the clock box has their speed as it opens [U]:
// seldom while it is hidden, then every second. On a thread, as asking can take longer than a frame.
void CountBytes() {
    const double wait = g_count.bytes && g_speedText.empty() ? kSpeedAgainMs : ClockShown() ? kSpeedMs : kSpeedHiddenMs;
    if (!CurrentSettings().clockNumbers || g_counting || MsSince(g_count.at) < wait) return;
    g_counting = true;
    std::thread([adapter = g_adapter, ui = winrt::Windows::System::DispatcherQueue::GetForCurrentThread()] {
        const bool look = NetworkChanged();
        Count now{look ? GetNetwork().adapter : adapter};
        now.bytes = NetworkBytes(now.adapter);
        now.at = Clock::now();
        ui.TryEnqueue([look, now] {
            g_counting = false;
            if (look) g_adapter = now.adapter;
            const Count last = std::exchange(g_count, now);
            const double ms = std::chrono::duration<double, std::milli>(now.at - last.at).count();
            // Not over a pause (the PC was locked or asleep), nor if it is another adapter, or one that began anew.
            const bool known = now.bytes && last.bytes && now.adapter == last.adapter && *now.bytes >= *last.bytes && ms < 2 * kSpeedHiddenMs;
            g_speedText = known ? SpeedText(*now.bytes - *last.bytes, ms) : L"";
            if (ClockShown()) DrawSpeed();
        });
    }).detach();
}

void ShowClock() {   // with the programs' icons: fading in, or in place of those that have stayed
    const D2D1_RECT_F at = PrepareClock();
    ++g_clockGeneration;
    if (!std::exchange(g_stayUntil, 0)) ui::JumpOpacity(g_clockPanel, 0);
    g_clock->Show(false);
    ui::Fade(g_clockPanel, 1, motion::kFadeInMs);
    OpenIcons(g_monitor, at, RestX());
}

void HideClock(bool animate) {
    g_stayUntil = 0;
    const unsigned generation = ++g_clockGeneration;
    CloseIcons(animate);
    if (!animate) {
        g_clock->Hide();
        return;
    }
    ui::Then([] { ui::Fade(g_clockPanel, 0, motion::kFadeOutMs); },
             [generation] {
                 if (generation == g_clockGeneration) g_clock->Hide();
             });
}

// Whether one of these keys or mouse buttons is down, or was since the last call. Which one is never kept.
bool Pressed(int first, int last) {
    bool any = false;
    for (int key = first; key <= last; ++key) any |= (GetAsyncKeyState(key) & 0x8001) != 0;   // all of them: asking takes the mark away
    return any;
}

// The bar (still out at the right) and the clock box (fading in) on monitor m. False: Windows refused the bar
// the keyboard.
bool Appear(HMONITOR m, bool activate) {
    ui::RememberForeground();
    Prepare(m);
    ++g_generation;
    g_bar->Place(m, {RestX(), 0, g_mon.w, g_mon.h});
    ui::JumpX(g_panel, OutX());
    ui::JumpOpacity(g_panel, 1);
    Solid(1);
    g_byMouse = false;
    const bool keyboard = g_bar->Show(activate);
    CloseSwitcher(true);   // only now: it gives the foreground back if the bar didn't take it
    ShowClock();
    RaiseEdges();   // our strips stay above the bar, for the next swipe (edge-spike findings, problem 7)
    return keyboard;
}

// Win+C: the bar slides in and takes the keyboard.
void OpenBar(HMONITOR m) {
    const auto start = Clock::now();
    const bool keyboard = Appear(m, true);
    ui::Move(g_panel, L"Offset.X", RestX(), motion::kEdgeUiMs);
    g_state = State::Open;
    g_barActive = keyboard;   // its WM_ACTIVATE came while it was still Hidden, so BarMessage skipped it
    Log("charms: open (keyboard) in %.1f ms%s", MsSince(start), keyboard ? "" : "; Windows refused it the keyboard");
}

void Invoke(int i) {
    Log("charms: %ls", kCharms[i].name);
    const HMONITOR m = g_monitor;
    if (kCharms[i].action == Action::Settings) {
        CloseBar(true);
        Do(Action::Settings, m);   // the pane takes over
    } else {
        Do(kCharms[i].action, m);   // while the bar still has the foreground, so the keys reach Windows
        CloseCharms(true);         // the bar, and a Settings pane that was open under it
    }
}

void OnHold() {   // Start has been pressed for kHoldMs, maybe. What it opens closes the bar, so lifting does nothing
    KillTimer(g_bar->Hwnd(), kHoldTimer);
    POINTER_INFO pi{};
    if (!g_pointer || !GetPointerInfo(*g_pointer, &pi) || !(pi.pointerFlags & POINTER_FLAG_INCONTACT)) return;   // its release never came
    const D2D1_POINT_2F p = g_bar->ToDip(pi.ptPixelLocation);
    if (std::hypot(p.x - g_downX, p.y - g_downY) < look::kTapSlop) Do(Action::ClickToDo, g_monitor);
}

bool BarMessage(UINT msg, WPARAM wp, LPARAM lp, LRESULT&) {
    if (!g_bar || g_state == State::Hidden || g_state == State::Tracking) return false;
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP: {
        POINTER_INFO pi{};
        const bool info = GetPointerInfo(GET_POINTERID_WPARAM(wp), &pi) != FALSE;
        if (!info && msg != WM_POINTERUP) return false;   // a release still unpresses
        const D2D1_POINT_2F p = info ? g_bar->ToDip(pi.ptPixelLocation) : D2D1_POINT_2F{};
        const int at = CharmAt(p.y, g_mon.h, Pitch());
        const UINT32 id = GET_POINTERID_WPARAM(wp);
        if (msg == WM_POINTERDOWN) {
            POINTER_INFO old{};
            if (!IS_POINTER_FIRSTBUTTON_WPARAM(wp)) return true;   // a right or middle click invokes nothing
            KillTimer(g_bar->Hwnd(), kHoldTimer);   // two fingers hold nothing
            // nor does a second finger; a release that never came doesn't block the next press
            if (g_pointer && g_pointer != id && GetPointerInfo(*g_pointer, &old) && (old.pointerFlags & POINTER_FLAG_INCONTACT))
                return true;
            g_pointer = id;
            g_pressed = at;
            g_downX = p.x;
            g_downY = p.y;
            if (at >= 0 && kCharms[at].action == Action::Start && HasClickToDo()) SetTimer(g_bar->Hwnd(), kHoldTimer, look::kHoldMs, nullptr);
        } else if (msg == WM_POINTERUPDATE) {
            if (g_pointer == id && std::hypot(p.x - g_downX, p.y - g_downY) >= look::kTapSlop) KillTimer(g_bar->Hwnd(), kHoldTimer);
            // the first button let go while another is held: no release of its own will come
            if (g_pointer == id && !IS_POINTER_FIRSTBUTTON_WPARAM(wp)) Unpress();
            g_hover = pi.pointerType == PT_MOUSE ? at : -1;
        } else {
            if (g_pointer != id) return true;
            const int pressed = g_pressed;
            Unpress();
            if (!info || IS_POINTER_CANCELED_WPARAM(wp)) return true;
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
    case WM_TIMER:
        if (wp != kHoldTimer) return false;
        OnHold();
        return true;
    case WM_POINTERCAPTURECHANGED:   // its release won't come
        if (g_pointer == UINT32(GET_POINTERID_WPARAM(wp))) Unpress();
        return true;
    case WM_POINTERLEAVE:   // of a pressed mouse too: Windows doesn't capture it for us, so its release may never come
        if (g_pointer == UINT32(GET_POINTERID_WPARAM(wp))) KillTimer(g_bar->Hwnd(), kHoldTimer);
        g_hover = -1;
        SetHighlight();
        return false;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            CloseCharms(true);
            ui::RestoreForeground();
            return true;
        }
        if (IconsKey(wp, (lp & (1 << 30)) != 0)) {
            if (!IconsFocused()) g_focus = std::max(g_focus, 0);   // back on the charms
        } else if (wp == VK_UP) {
            g_focus = g_focus <= 0 ? kCharmCount - 1 : g_focus - 1;
        } else if (wp == VK_DOWN) {
            g_focus = (g_focus + 1) % kCharmCount;
        } else if ((wp == VK_RETURN || wp == VK_SPACE) && g_focus >= 0) {
            Invoke(g_focus);
            return true;
        }
        SetHighlight();
        return true;
    case WM_CONTEXTMENU:   // the menu key or Shift+F10 (-1)
        return lp == -1 && IconsMenuKey();
    case WM_ACTIVATE:   // a tap or click outside made something else active: close, and the tap goes through [U]
        g_barActive = LOWORD(wp) != WA_INACTIVE;
        if (LOWORD(wp) == WA_INACTIVE && !ui::IsOurs(reinterpret_cast<HWND>(lp))) CharmsLostForeground();
        return false;
    }
    return false;
}

void Close(bool animate, bool stay) {   // stay: not the clock and the icons
    if (g_state == State::Hidden) {
        if (!animate && g_bar) {   // it may still be sliding out
            ++g_generation;
            g_bar->Hide();
            HideClock(false);
        } else if (g_stayUntil) {
            HideClock(true);
        }
        return;
    }
    g_state = State::Hidden;
    g_byMouse = false;
    g_barActive = false;
    Unpress();
    ResetCorners();   // a cursor resting in the corner doesn't reopen what just closed
    if (!stay) HideClock(animate);
    const unsigned generation = ++g_generation;
    if (!animate) {
        g_bar->Hide();
        return;
    }
    ui::Then([] { ui::Move(g_panel, L"Offset.X", OutX(), motion::kEdgeUiMs); },
             [generation] {
                 if (generation == g_generation) g_bar->Hide();   // else opened again meanwhile
             });
}
}   // namespace

void CharmsToggle() {
    if (CharmsShowing()) {
        CloseCharms(true);
        ui::RestoreForeground();
    } else {
        OpenBar(MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY));
    }
}

bool CharmsSwipeBegin(HMONITOR m) {
    if (g_state != State::Hidden && g_state != State::Hint) return false;   // over the mouse's hint too
    const auto start = Clock::now();
    Appear(m, false);
    g_state = State::Tracking;
    Log("charms: swipe in %.1f ms", MsSince(start));
    return true;
}

void CharmsSwipeTrack(D2D1_POINT_2F finger) {   // the bar's left edge stays under the finger, up to fully in
    if (g_state == State::Tracking) ui::JumpX(g_panel, std::clamp(finger.x / ui::UiScale(), RestX(), OutX()));
}

void CharmsSwipeEnd(SwipeResult result) {
    if (g_state != State::Tracking) return;
    if (result != SwipeResult::Commit) {
        CloseBar(true);
        return;
    }
    g_state = State::Open;
    ui::Move(g_panel, L"Offset.X", RestX(), motion::kEdgeUiMs);
    const bool keyboard = ui::Activate(g_bar->Hwnd());   // our strip had the touch, so Windows lets us
    g_barActive = keyboard;   // also when it already had the foreground, which sends no WM_ACTIVATE
    Log("charms: open (touch)%s", keyboard ? "" : "; Windows refused it the keyboard");
}

bool CharmsHint(HMONITOR m) {
    if (g_state != State::Hidden) return false;
    ui::RememberForeground();   // as Appear does: Esc after corner > Settings goes back to this window
    Prepare(m);
    ++g_generation;
    const float top = CharmCenterY(0, g_mon.h, Pitch()) - Pitch() / 2;
    const float bottom = CharmCenterY(kCharmCount - 1, g_mon.h, Pitch()) + Pitch() / 2;
    g_bar->Place(m, {RestX(), top, g_mon.w, bottom});   // only the charms' column: the corners stay clickable [C]
    g_byMouse = true;
    ui::JumpX(g_panel, RestX() + motion::kEdgeUiDip);
    ui::JumpOpacity(g_panel, 0);
    Solid(0);
    g_bar->Show(false);
    RaiseEdges();
    ui::Move(g_panel, L"Offset.X", RestX(), motion::kEdgeUiMs);
    ui::Fade(g_panel, 1, motion::kFadeInMs);
    g_state = State::Hint;
    Log("charms: hint");
    return true;
}

bool OnCharmsHint(POINT c) {
    RECT charms;
    return g_state == State::Hint && GetWindowRect(g_bar->Hwnd(), &charms) && PtInRect(&charms, c);
}

void CharmsMouseOpen() {
    if (g_state != State::Hint) return;
    CloseSwitcher(true);
    g_bar->Place(g_monitor, {RestX(), 0, g_mon.w, g_mon.h});
    ui::Fade(g_background, 1, motion::kFadeInMs);
    for (const auto& label : g_labels) ui::Fade(label, 1, motion::kFadeInMs);
    ShowClock();
    g_state = State::Open;
    Log("charms: open (mouse)");
}

void CharmsMouseLeave() {
    if (!g_byMouse || g_state == State::Hidden) return;
    if (g_state == State::Open && IconsShown()) {
        g_stayUntil = GetTickCount64() + kStayMs;
        Pressed(1, 0xFE);   // from now on
    }
    Close(true, g_stayUntil != 0);   // also after a hint, while they still stay from before
}

void PollCharms(POINT c) {
    CountBytes();
    if (!g_stayUntil) return;
    RECT clock;
    const bool on = IconsTouched() || OnIcons(c) || (GetWindowRect(g_clock->Hwnd(), &clock) && PtInRect(&clock, c));
    const bool touch = TouchedLately() && !IconsTouched(), button = Pressed(VK_LBUTTON, VK_XBUTTON2), key = Pressed(VK_BACK, 0xFE);
    if (touch || key || (button && !on) || (!on && GetTickCount64() >= g_stayUntil)) HideClock(true);
    else if (on) g_stayUntil = GetTickCount64() + kLeftMs;
}

void CharmsForeground(HWND w) {
    IconsForeground(w);
    if (!w || ui::IsOurs(w)) return;
    if (g_stayUntil) HideClock(true);
    // A bar Windows refused the foreground gets no WM_ACTIVATE: a tap outside shows up here [U]. One the mouse opened never has it,
    // and stays, but not over what a tapped icon opened.
    if (g_state == State::Open && !g_barActive && (!g_byMouse || (IconClicked() && OfClickedProgram(w)))) CharmsLostForeground();
}

void CloseBar(bool animate) { Close(animate, false); }

void CloseCharms(bool animate) {
    CloseBar(animate);
    ClosePane(animate);
}

bool CharmsShowing() { return (g_state != State::Hidden && g_state != State::Hint) || PaneOpen(); }   // a hint doesn't count

bool CharmsTakeForeground() {   // the mouse's bar only had it if it was pressed; over a pane, the pane takes it
    return g_state == State::Open && (!g_byMouse || !PaneOpen()) ? ui::Activate(g_bar->Hwnd()) : PaneTakeForeground();
}

void WarmCharms() {
    if (g_state != State::Hidden) return;
    Prepare(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
    PrepareClock();
    WarmIcons();
    HasClickToDo();
}
