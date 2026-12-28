#include "edges.h"
#include <shellscalingapi.h>
#include <hidusage.h>
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <map>
#include <utility>
#include <vector>
#include "attention.h"
#include "card.h"
#include "charms.h"
#include "edge_geometry.h"
#include "files.h"
#include "foreground_news.h"
#include "look.h"
#include "maximizer.h"
#include "mode.h"
#include "panel_place.h"
#include "raw_touch.h"
#include "search_flip.h"
#include "start.h"
#include "switcher.h"
#include "ui.h"
#include "windows.h"

namespace {
struct Strip {
    Edge edge = Edge::Right;
    HWND hwnd = nullptr;
    HMONITOR monitor = nullptr;
    RECT monitorRect{}, rect{};
    UINT dpi = 96;
    HANDLE touchscreen = nullptr;   // the top one's, whose reports have the swipe
    bool passthrough = false;
};
std::vector<Strip> g_strips;   // the one at the top first: the side ones lie above it in the corners
HWND g_app = nullptr;
float g_sideDip = kSideStripDip;   // the width of the left and the right strips (settings.json)
HWINEVENTHOOK g_foregroundHook = nullptr;
ForegroundNews g_news;
uint64_t g_lastTouchMs = 0;

// Who takes the swipes from an edge, and when one commits. After a Begin that says yes come Tracks and one End.
struct Taker {
    SwipeParams params;
    bool (*begin)(HMONITOR monitor, D2D1_POINT_2F down);   // where the finger came down, as below
    void (*track)(D2D1_POINT_2F finger);   // DIPs from the monitor's top left
    void (*end)(SwipeResult result);
};
constexpr Taker kTakers[] = {   // Edge's order
    {{.commitDip = kCardCommitDip}, [](HMONITOR m, D2D1_POINT_2F) { return CardSwipeBegin(m); }, CardSwipeTrack, CardSwipeEnd},   // the previous window
    // The charms commit once the bar is half out (Windows 8.1 opened it then); the generic 120 DIP of Plan 1's
    // recognizer is wider than the 86 DIP bar, so a quick swipe that slowed before lift-off fell back.
    {{.commitDip = look::kBarWidth / 2}, [](HMONITOR m, D2D1_POINT_2F) { return CharmsSwipeBegin(m); }, CharmsSwipeTrack, CharmsSwipeEnd},
    // The window under the finger. Only how far in it is let go decides, as the outline says, and not how fast.
    {{.flickDipPerMs = std::numeric_limits<float>::infinity()}, TopSwipeBegin, TopSwipeTrack, TopSwipeEnd},
};

struct Gesture {   // the one touch swipe in progress; strip < 0 when there is none
    int strip = -1;
    UINT32 id = 0;   // Windows' pointer ID; at the top, the touchscreen's own
    POINT down{}, at{};
    EdgeSwipe swipe{};   // braces: its constructor is explicit, which Gesture{} would otherwise copy-initialise through
    float lastDip = 0;
    uint64_t lastMs = 0;
    uint64_t downMs = 0;
    bool begun = false, taken = false;   // it engaged; the edge's taker took it
} g_gesture;

constexpr wchar_t kStripClass[] = L"metro11-strip";
constexpr float kOneFingerDip = 24;   // two fingers are never so near
constexpr uint64_t kSilentMs = 200;   // a contact the touchscreen says nothing of for so long has gone: a finger at rest is reported too
std::map<UINT32, uint64_t> g_contacts;   // the touchscreen's that are down, and when it last said so

void SetPassthrough(Strip& s, bool on) {
    if (s.passthrough == on) return;
    s.passthrough = on;
    const LONG_PTR ex = GetWindowLongPtrW(s.hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(s.hwnd, GWL_EXSTYLE, on ? ex | WS_EX_TRANSPARENT : ex & ~LONG_PTR(WS_EX_TRANSPARENT));
}

void EndGesture(SwipeResult r) {
    static constexpr const char* kResults[] = {"tap", "commit", "back", "cancel", "lost"};   // SwipeResult's order
    static constexpr const char* kEdges[] = {"left", "right", "top"};
    const Edge edge = g_strips[g_gesture.strip].edge;
    const Gesture g = std::exchange(g_gesture, Gesture{});   // over before the taker hears of it: it can't end twice
    Log("edges: %s swipe %s, %.0f DIP in at most, released at %.0f, %llu ms", kEdges[int(edge)], kResults[int(r)], double(g.swipe.MaxInward()), double(g.lastDip), static_cast<unsigned long long>(g.lastMs - g.downMs));
    if (g.taken) kTakers[int(edge)].end(r);
}

void Sample(POINT at, uint64_t ms) {   // where the gesture's finger is now
    Gesture& g = g_gesture;
    const Strip& s = g_strips[size_t(g.strip)];
    g.at = at;
    g.lastDip = InwardDip(s.edge, s.monitorRect, s.dpi, at);
    g.lastMs = ms;
}

void Down(int strip, UINT32 id, POINT at, uint64_t ms) {
    const Edge edge = g_strips[size_t(strip)].edge;
    SwipeParams params = kTakers[int(edge)].params;
    g_gesture = Gesture{};
    g_gesture.strip = strip;
    g_gesture.id = id;
    g_gesture.down = at;
    g_gesture.downMs = ms;
    Sample(at, ms);
    // The top strip is as wide as the way in that makes a swipe, so there it counts from where the finger came down: else a tap
    // at the strip's rim that slips a little is one.
    if (edge == Edge::Top) params.engageDip += g_gesture.lastDip;
    g_gesture.swipe = EdgeSwipe(params);
    g_gesture.swipe.Down(g_gesture.lastDip, ms);
}

D2D1_POINT_2F OnItsMonitor(const Strip& s, POINT p) {   // in DIPs from the top left
    return {float(p.x - s.monitorRect.left) * 96.0f / float(s.dpi), float(p.y - s.monitorRect.top) * 96.0f / float(s.dpi)};
}

void Track() {   // the edge's taker hears of the last sample
    const Strip& s = g_strips[size_t(g_gesture.strip)];
    if (g_gesture.taken) kTakers[int(s.edge)].track(OnItsMonitor(s, g_gesture.at));
}

void Follow() {   // the finger has moved to the last sample
    Gesture& g = g_gesture;
    const Strip s = g_strips[size_t(g.strip)];   // a copy: they can be rebuilt within begin
    const Taker& taker = kTakers[int(s.edge)];
    g.swipe.Move(g.lastDip, g.lastMs);
    if (g.swipe.Engaged() && !g.begun) {
        g.begun = true;
        CloseAttention();
        const bool taken = taker.begin(s.monitor, OnItsMonitor(s, g.down));
        if (g.strip < 0) {   // the strips were refreshed meanwhile, so the gesture ended
            if (taken) taker.end(SwipeResult::Lost);
            return;
        }
        g.taken = taken;
    }
    Track();
}

void OnPointer(Strip& s, UINT msg, WPARAM wp) {
    Gesture& g = g_gesture;
    const int index = int(&s - g_strips.data());
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const bool top = s.edge == Edge::Top;
    if (top && info && pi.pointerType == PT_TOUCH) return;   // it only keeps the touch from the app: OnRawTouch has the swipe
    const bool mine = !top && g.strip == index && g.id == id;
    if (mine && info) Sample(pi.ptPixelLocation, pi.dwTime);
    switch (msg) {
    case WM_POINTERDOWN:
        if (!info) return;
        // The old gesture gives way if its finger is gone (its up never came), or if nobody took it and this is another
        // strip: a thumb that rests on one edge must not block the others.
        if (pi.pointerType == PT_TOUCH && g.strip >= 0) {
            POINTER_INFO old{};
            const bool fromTop = g_strips[size_t(g.strip)].edge == Edge::Top;   // OnRawTouch knows about its finger
            if ((g.strip != index && !g.taken) || (!fromTop && (g.id == id || !GetPointerInfo(g.id, &old) ||
                !(old.pointerFlags & POINTER_FLAG_INCONTACT)))) {
                const HWND strip = s.hwnd;
                EndGesture(SwipeResult::Lost);
                if (size_t(index) >= g_strips.size() || g_strips[size_t(index)].hwnd != strip) return;   // refreshed meanwhile: s is gone
            }
        }
        if (pi.pointerType == PT_TOUCH && g.strip < 0) {
            Down(index, id, pi.ptPixelLocation, pi.dwTime);
        } else if (pi.pointerType != PT_TOUCH) {
            SetPassthrough(s, true);   // a mouse or pen press that beat the switch to click-through
        }
        return;
    case WM_POINTERUPDATE:
        if (mine && info) {
            Follow();   // s may be gone after this
        } else if (info && (pi.pointerType == PT_PEN || (pi.pointerType != PT_TOUCH && !ui::CursorSuppressed()))) {
            SetPassthrough(s, true);   // a hovering pen, or the mouse or touchpad (not moves Windows makes up while touch is in use)
        }
        return;
    default:   // WM_POINTERUP, WM_POINTERCAPTURECHANGED
        if (!mine) return;
        // Windows took the touch away (Win+L, for one): nothing is done, wherever the finger was.
        const bool lost = msg == WM_POINTERCAPTURECHANGED || IS_POINTER_CANCELED_WPARAM(wp);
        if (!lost) Track();   // it can lift further on than the last update said
        if (g.strip < 0) return;   // refreshed meanwhile
        EndGesture(lost ? SwipeResult::Lost : g.swipe.Up(g.lastDip, g.lastMs));
    }
}

// The lock screen or the secure desktop is up. The touchscreen's reports go on coming.
bool ScreenLocked() {
    POINT cursor{};
    return !GetCursorPos(&cursor) || ExeName(GetForegroundWindow()) == L"LockApp.exe";
}

// Where a contact is on the screen. False: that can't be told, as the display is going.
bool Where(const Contact& c, POINT& at) {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof mi;
    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    // The orientation is read each time, which takes 0.01 ms: when the display turns upside down, its rectangle stays the same.
    if (!GetMonitorInfoW(g_strips.front().monitor, &mi) || !EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode)) return false;
    at = OnMonitor(c.x, c.y, mode.dmDisplayOrientation, mi.rcMonitor);
    return true;
}

// Only while there is a strip at the top, which is the first one then. through: it was click-through as the report came, so a
// finger that has just come down is the app's.
void OnContact(const Contact& c, uint64_t now, bool through) {
    const bool known = now - std::exchange(g_contacts[c.id], now) <= kSilentMs;   // it was down before
    if (!c.down) g_contacts.erase(c.id);
    Gesture& g = g_gesture;
    POINT at{};
    if (g.strip == 0) {
        // A second finger, or the first one's end never came. A palm beside it changes nothing, but as one it swipes no more.
        if (c.down && (c.palm ? c.id == g.id : !known)) {
            EndGesture(SwipeResult::Lost);
        } else if (c.id == g.id && !c.down) {
            EndGesture(g.swipe.Up(g.lastDip, now));
        } else if (c.id == g.id && Where(c, at)) {
            Sample(at, now);
            Follow();
        }
        return;
    }
    if (!c.down || c.palm || known || g.taken || through || !Where(c, at)) return;   // what began as a palm stays the app's: it is known
    for (const Strip& t : g_strips)
        if ((PtInRect(&t.rect, at) != FALSE) != (t.edge == Edge::Top)) return;   // not on the top one, or on a side one too: the corners are theirs
    // On a side strip nobody took it: a thumb that rests there gives way. Unless it is this very finger, in the corner, which
    // both of them see, a pixel or so apart.
    const float apart = float(std::max(std::abs(at.x - g.at.x), std::abs(at.y - g.at.y))) * 96.0f / float(g_strips.front().dpi);
    if ((g.strip >= 0 && apart < kOneFingerDip) || ScreenLocked()) return;
    LoseSwipe();
    Down(0, c.id, at, now);
}

LRESULT CALLBACK StripProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Strip* s = nullptr;
    for (Strip& t : g_strips)
        if (t.hwnd == hwnd) s = &t;
    if (!s) return DefWindowProcW(hwnd, msg, wp, lp);   // messages during CreateWindowEx
    switch (msg) {
    case WM_POINTERDOWN:
    case WM_POINTERUPDATE:
    case WM_POINTERUP:
    case WM_POINTERCAPTURECHANGED:
        OnPointer(*s, msg, wp);
        return 0;   // handled, so Windows doesn't turn it into mouse input
    case WM_POINTERACTIVATE:
        return PA_NOACTIVATE;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_DPICHANGED:
        PostMessageW(g_app, kEdgesRefreshMessage, 0, 0);
        return 0;
    case WM_CLOSE:
        PostMessageW(g_app, WM_CLOSE, 0, 0);   // a polite close of the process (taskkill, Restart Manager): quit through the app's Quit path
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void DestroyStrips() {
    LoseSwipe();
    for (const Strip& s : g_strips) DestroyWindow(s.hwnd);
    g_strips.clear();
}

// The strips that belong on the screens now, without their windows.
std::vector<Strip> WantedStrips() {
    std::vector<Strip> strips;
    const auto live = RealWindowsSettings().readEdgeSwipes();
    const bool left = live && !live->left, right = live && !live->right;   // ours would fight Windows' own swipe
    if (!left) Log("edges: Windows' left-edge swipe is on or unknown, so no strips there");
    if (!right) Log("edges: Windows' right-edge swipe is on or unknown, so no strips there");
    UINT32 count = 0;
    GetPointerDevices(&count, nullptr);
    std::vector<POINTER_DEVICE_INFO> devices(count);
    if (count && !GetPointerDevices(&count, devices.data())) count = 0;
    bool first = true;   // the top edge works on one touchscreen
    for (UINT32 i = 0; i < count; ++i) {
        const HMONITOR m = devices[i].monitor;
        if (devices[i].pointerDeviceType != POINTER_DEVICE_TYPE_TOUCH || !m) continue;
        bool have = false;
        for (const Strip& s : strips) have = have || s.monitor == m;
        if (have) continue;   // two touch devices on one display
        const bool top = std::exchange(first, false);
        MONITORINFO mi{sizeof mi};
        if (!GetMonitorInfoW(m, &mi)) {   // it just went: a display change follows
            Log("edges: no strips on a display that can't be read (error %lu)", GetLastError());
            continue;
        }
        const RECT& r = mi.rcMonitor;
        UINT dpi = 96, dpiY = 96;
        GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpi, &dpiY);
        const RECT beyond{r.left - 1, r.top, r.left, r.bottom}, above{r.left, r.top - 1, r.right, r.top};   // the pixels next to the left edge; the top one
        if (top && !MonitorFromRect(&above, MONITOR_DEFAULTTONULL))
            strips.insert(strips.begin(), {.edge = Edge::Top, .monitor = m, .monitorRect = r,
                                           .rect = StripRect(Edge::Top, r, dpi, kTopStripDip), .dpi = dpi, .touchscreen = devices[i].device});
        if (left && !MonitorFromRect(&beyond, MONITOR_DEFAULTTONULL))
            strips.push_back({.edge = Edge::Left, .monitor = m, .monitorRect = r,
                              .rect = StripRect(Edge::Left, r, dpi, g_sideDip), .dpi = dpi});
        if (right)
            strips.push_back({.edge = Edge::Right, .monitor = m, .monitorRect = r,
                              .rect = StripRect(Edge::Right, r, dpi, g_sideDip), .dpi = dpi});
    }
    return strips;
}

bool SamePlace(const Strip& a, const Strip& b) {
    return a.edge == b.edge && a.monitor == b.monitor && a.dpi == b.dpi && a.touchscreen == b.touchscreen &&
           EqualRect(&a.monitorRect, &b.monitorRect) && EqualRect(&a.rect, &b.rect);
}

void OnForeground(HWND w) {
    PanelForeground(w);   // first: the others ask where it is
    RaiseEdges();
    SeeForeground(w);
    AttentionForeground(w);
    CharmsForeground(w);
    SwitcherForeground(w);
    StartForeground(w);
    SearchFlipForeground(w);
}
}   // namespace

void StartEdges(HWND app) {
    if (g_app) return;
    g_app = app;
    [[maybe_unused]] static const bool registered = [app] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = StripProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        wc.lpszClassName = kStripClass;
        RegisterPointerDeviceNotifications(app, FALSE);   // WM_POINTERDEVICECHANGE when a touchscreen comes or goes
        if (RegisterClassW(&wc)) return true;
        Log("edges: can't register the strip class (error %lu)", GetLastError());
        return false;
    }();
    const RAWINPUTDEVICE touch{HID_USAGE_PAGE_DIGITIZER, HID_USAGE_DIGITIZER_TOUCH_SCREEN, RIDEV_INPUTSINK, app};
    if (!RegisterRawInputDevices(&touch, 1, sizeof touch)) Log("edges: no raw touch input (error %lu)", GetLastError());
    g_foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                       [](HWINEVENTHOOK, DWORD, HWND w, LONG, LONG, DWORD, DWORD) { if (g_news.Event(uintptr_t(w), uintptr_t(GetForegroundWindow()))) OnForeground(w); }, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
    g_news = ForegroundNews{uintptr_t(GetForegroundWindow())};
    if (!g_foregroundHook) Log("edges: no foreground hook (error %lu)", GetLastError());
    Recent() = {};   // without the hook nobody saw what was in front since: the Z order knows better
    SeeForeground(WindowInFront());
    RefreshEdges();
}

void StopEdges() {
    if (!g_app) return;
    DestroyStrips();
    if (g_foregroundHook) UnhookWinEvent(g_foregroundHook);
    g_foregroundHook = nullptr;
    const RAWINPUTDEVICE touch{HID_USAGE_PAGE_DIGITIZER, HID_USAGE_DIGITIZER_TOUCH_SCREEN, RIDEV_REMOVE, nullptr};
    RegisterRawInputDevices(&touch, 1, sizeof touch);
    g_app = nullptr;
}

void RefreshEdges() {
    if (!g_app) return;   // the mode is off
    LoseSwipe();
    std::vector<Strip> wanted = WantedStrips();
    // One display change asks several times: each strip's WM_DPICHANGED, the app's WM_DISPLAYCHANGE and
    // WM_POINTERDEVICECHANGE. The first time rebuilds the strips; then they are where they belong.
    if (std::equal(wanted.begin(), wanted.end(), g_strips.begin(), g_strips.end(), SamePlace)) {
        RaiseEdges();   // Start's new layout went over them, or Windows moved them
        return;
    }
    DestroyStrips();
    for (Strip& s : wanted) {
        s.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, kStripClass, L"",
                                 WS_POPUP, s.rect.left, s.rect.top, s.rect.right - s.rect.left,
                                 s.rect.bottom - s.rect.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        const DWORD error = GetLastError();
        g_strips.push_back(s);   // also without a window: else every refresh would rebuild the others
        if (!s.hwnd) {
            Log("edges: can't create a strip (error %lu)", error);
            continue;
        }
        SetLayeredWindowAttributes(s.hwnd, 0, 1, LWA_ALPHA);   // invisible; alpha 0 would let touch through too
        ShowWindow(s.hwnd, SW_SHOWNOACTIVATE);
        Log("edges: strip on %ld,%ld-%ld,%ld at %u dpi", s.rect.left, s.rect.top, s.rect.right, s.rect.bottom, s.dpi);
    }
    if (SwitcherWindow()) RaiseEdges();   // the new left ones came over it
}

void PollEdges(POINT cursor) {
    if (const HWND front = GetForegroundWindow(); g_news.Poll(uintptr_t(front))) OnForeground(front);
    POINTER_INFO pi{};
    if (g_gesture.strip >= 0) {
        const bool top = g_strips[size_t(g_gesture.strip)].edge == Edge::Top;
        const bool silent = top && GetTickCount64() - g_gesture.lastMs > kSilentMs;
        const bool gone = top                                 ? silent || ScreenLocked()
                          : GetPointerInfo(g_gesture.id, &pi) ? !(pi.pointerFlags & POINTER_FLAG_INCONTACT)
                                                              : GetLastError() == ERROR_INVALID_PARAMETER;
        if (silent && g_gesture.taken) CloseCard();   // at once: with a slide back it would be there for too long after the finger
        if (gone) LoseSwipe();   // the finger has gone, and its up never came: nothing of the swipe may stay up
    }
    // While the mouse drags something, it tells only the window the drag began in: a strip in its way would never let it through.
    const bool drags = !TouchedLately() && ui::MouseButtonHeld();
    for (Strip& s : g_strips) {
        const bool away = StripShouldReturn(s.rect, s.dpi, 16.0f, cursor);
        if (away || drags) SetPassthrough(s, !away);
    }
}

void LoseSwipe() {
    if (g_gesture.strip >= 0) EndGesture(SwipeResult::Lost);
}

void OnRawTouch(HRAWINPUT input) {   // this touch already has its target; the next one is ours
    g_lastTouchMs = GetTickCount64();
    const bool through = !g_strips.empty() && g_strips.front().passthrough;
    for (Strip& s : g_strips) SetPassthrough(s, false);
    const auto touchscreen = [] { return g_strips.empty() ? nullptr : g_strips.front().touchscreen; };   // null: there is no strip at the top
    if (!touchscreen()) return;
    for (const Contact& c : ReadContacts(input, touchscreen()))
        if (touchscreen()) OnContact(c, g_lastTouchMs, through);   // the one before can have had the strips rebuilt
}

// There is no fixed Z order. All our windows are topmost, the one shown last lies over the others (Layer::Show), and this
// follows, so the strips lie over all of them. The exceptions: the corner's tip, which covers the left one there until the next
// call; the names and Start's row belong to the switcher's strip, which keeps them over it whatever is activated; the card's
// outline and colour go right below that strip while it is open, else below the card (card.cpp); and the left and the top edge
// strips go below an open strip, and the sign of an app that wants attention over the left one, here.
void RaiseEdges() {
    const HWND switcher = SwitcherWindow();   // while it is open a swipe from the left or the top does nothing, and its pictures reach to the edge
    for (const Strip& s : g_strips)
        SetWindowPos(s.hwnd, s.edge != Edge::Right && switcher ? switcher : HWND_TOPMOST, s.rect.left, s.rect.top, s.rect.right - s.rect.left,
                     s.rect.bottom - s.rect.top, SWP_NOACTIVATE);
    if (const HWND sign = AttentionWindow()) SetWindowPos(sign, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool Swiping() { return g_gesture.begun; }

bool TouchedLately() { return GetTickCount64() - g_lastTouchMs < 500; }

void SetSideStripWidth(float dip) {
    g_sideDip = dip;
    RefreshEdges();   // does nothing while the mode is off
}
