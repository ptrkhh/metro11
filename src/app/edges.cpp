#include "edges.h"
#include <shellscalingapi.h>
#include <hidusage.h>
#include <algorithm>
#include <format>
#include <string>
#include <utility>
#include <vector>
#include "card.h"
#include "charms.h"
#include "edge_geometry.h"
#include "files.h"
#include "look.h"
#include "mode.h"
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
    bool passthrough = false;
};
std::vector<Strip> g_strips;
HWND g_app = nullptr;
float g_rightDip = kRightStripDip;   // the right strip's width (settings.json)
HWINEVENTHOOK g_foregroundHook = nullptr;
uint64_t g_lastTouchMs = 0;

// Who takes the swipes from an edge, and when one commits. After a Begin that says yes come Tracks and one End.
struct Taker {
    SwipeParams params;
    bool (*begin)(HMONITOR monitor);
    void (*track)(D2D1_POINT_2F finger);   // DIPs from the monitor's top left
    void (*end)(SwipeResult result);
};
constexpr Taker kTakers[] = {   // Edge's order
    {{.commitDip = 80}, CardSwipeBegin, CardSwipeTrack, CardSwipeEnd},   // the previous window
    // The charms commit once the bar is half out (Windows 8.1 opened it then); the generic 120 DIP of Plan 1's
    // recognizer is wider than the 86 DIP bar, so a quick swipe that slowed before lift-off fell back.
    {{.commitDip = look::kBarWidth / 2}, CharmsSwipeBegin, CharmsSwipeTrack, CharmsSwipeEnd},
};

struct Gesture {   // the one touch swipe in progress; strip < 0 when there is none
    int strip = -1;
    UINT32 id = 0;
    EdgeSwipe swipe{};   // braces: its constructor is explicit, which Gesture{} would otherwise copy-initialise through
    float lastDip = 0;
    uint64_t lastMs = 0;
    uint64_t downMs = 0;
    std::vector<std::pair<float, uint64_t>> track;   // where the finger was, and when, for the log
    bool begun = false, taken = false;   // it engaged; the edge's taker took it
} g_gesture;

constexpr wchar_t kStripClass[] = L"metro11-strip";
constexpr size_t kTrackMost = 60;

void SetPassthrough(Strip& s, bool on) {
    if (s.passthrough == on) return;
    s.passthrough = on;
    const LONG_PTR ex = GetWindowLongPtrW(s.hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(s.hwnd, GWL_EXSTYLE, on ? ex | WS_EX_TRANSPARENT : ex & ~LONG_PTR(WS_EX_TRANSPARENT));
}

void EndGesture(SwipeResult r) {
    static constexpr const char* kResults[] = {"tap", "commit", "back", "cancel"};   // SwipeResult's order
    const Edge edge = g_strips[g_gesture.strip].edge;
    const Gesture g = std::exchange(g_gesture, Gesture{});   // over before the taker hears of it: it can't end twice
    std::string track;   // DIP@ms, at most kTrackMost of them, the first and the last among them
    const size_t all = g.track.size(), shown = std::min(all, kTrackMost);
    for (size_t i = 0; i < shown; ++i) {
        const auto& [dip, ms] = g.track[shown < all ? i * (all - 1) / (shown - 1) : i];
        track += std::format(" {:.0f}@{}", dip, ms - g.downMs);
    }
    Log("edges: %s swipe %s, %.0f DIP in at most, released at %.0f, %llu ms:%s", edge == Edge::Left ? "left" : "right", kResults[int(r)], double(g.swipe.MaxInward()), double(g.lastDip), static_cast<unsigned long long>(g.lastMs - g.downMs), track.c_str());
    if (g.taken) kTakers[int(edge)].end(r);
}

void OnPointer(Strip& s, UINT msg, WPARAM wp) {
    Gesture& g = g_gesture;
    const int index = int(&s - g_strips.data());
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const bool mine = g.strip == index && g.id == id;
    const Taker& taker = kTakers[int(s.edge)];
    if (mine && info) {
        g.lastDip = InwardDip(s.edge, s.monitorRect, s.dpi, pi.ptPixelLocation);
        g.lastMs = pi.dwTime;
        g.track.push_back({g.lastDip, g.lastMs});
    }
    switch (msg) {
    case WM_POINTERDOWN:
        if (!info) return;
        // The old gesture gives way if its finger is gone (its up never came), or if nobody took it and this is another
        // strip: a thumb that rests on one edge must not block the others.
        if (pi.pointerType == PT_TOUCH && g.strip >= 0) {
            POINTER_INFO old{};
            if ((g.strip != index && !g.taken) || g.id == id || !GetPointerInfo(g.id, &old) ||
                !(old.pointerFlags & POINTER_FLAG_INCONTACT)) {
                const HWND strip = s.hwnd;
                EndGesture(SwipeResult::Cancel);
                if (size_t(index) >= g_strips.size() || g_strips[size_t(index)].hwnd != strip) return;   // refreshed meanwhile: s is gone
            }
        }
        if (pi.pointerType == PT_TOUCH && g.strip < 0) {
            g.strip = index;
            g.id = id;
            g.lastDip = InwardDip(s.edge, s.monitorRect, s.dpi, pi.ptPixelLocation);
            g.lastMs = pi.dwTime;
            g.downMs = pi.dwTime;
            g.track = {{g.lastDip, g.lastMs}};
            g.swipe = EdgeSwipe(taker.params);
            g.swipe.Down(g.lastDip, g.lastMs);
        } else if (pi.pointerType != PT_TOUCH) {
            SetPassthrough(s, true);   // a mouse or pen press that beat the switch to click-through
        }
        return;
    case WM_POINTERUPDATE:
        if (mine && info) {
            g.swipe.Move(g.lastDip, g.lastMs);
            if (g.swipe.Engaged() && !g.begun) {
                g.begun = true;
                const bool taken = taker.begin(s.monitor);
                if (g.strip != index) {   // the strips were refreshed meanwhile: the gesture ended, and s may be gone
                    if (taken) taker.end(SwipeResult::Cancel);
                    return;
                }
                g.taken = taken;
            }
            if (g.taken)
                taker.track({float(pi.ptPixelLocation.x - s.monitorRect.left) * 96.0f / float(s.dpi),
                             float(pi.ptPixelLocation.y - s.monitorRect.top) * 96.0f / float(s.dpi)});
        } else if (info && (pi.pointerType == PT_PEN || (pi.pointerType != PT_TOUCH && !ui::CursorSuppressed()))) {
            SetPassthrough(s, true);   // a hovering pen, or the mouse or touchpad (not moves Windows makes up while touch is in use)
        }
        return;
    default:   // WM_POINTERUP, WM_POINTERCAPTURECHANGED
        if (!mine) return;
        // Windows took the touch away (Win+L, for one): never a commit, wherever the finger was.
        const bool lost = msg == WM_POINTERCAPTURECHANGED || IS_POINTER_CANCELED_WPARAM(wp);
        EndGesture(lost ? SwipeResult::Cancel : g.swipe.Up(g.lastDip, g.lastMs));
    }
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
    if (g_gesture.strip >= 0) EndGesture(SwipeResult::Cancel);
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
    if (!left && !right) return strips;
    UINT32 count = 0;
    GetPointerDevices(&count, nullptr);
    std::vector<POINTER_DEVICE_INFO> devices(count);
    if (count && !GetPointerDevices(&count, devices.data())) count = 0;
    for (UINT32 i = 0; i < count; ++i) {
        const HMONITOR m = devices[i].monitor;
        if (devices[i].pointerDeviceType != POINTER_DEVICE_TYPE_TOUCH || !m) continue;
        bool have = false;
        for (const Strip& s : strips) have = have || s.monitor == m;
        if (have) continue;   // two touch devices on one display
        MONITORINFO mi{sizeof mi};
        if (!GetMonitorInfoW(m, &mi)) {   // it just went: a display change follows
            Log("edges: no strips on a display that can't be read (error %lu)", GetLastError());
            continue;
        }
        const RECT& r = mi.rcMonitor;
        UINT dpi = 96, dpiY = 96;
        GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dpi, &dpiY);
        const RECT beyond{r.left - 1, r.top, r.left, r.bottom};   // the pixels next to the left edge
        if (left && !MonitorFromRect(&beyond, MONITOR_DEFAULTTONULL))
            strips.push_back({.edge = Edge::Left, .monitor = m, .monitorRect = r,
                              .rect = StripRect(Edge::Left, r, dpi, kLeftStripDip), .dpi = dpi});
        if (right)
            strips.push_back({.edge = Edge::Right, .monitor = m, .monitorRect = r,
                              .rect = StripRect(Edge::Right, r, dpi, g_rightDip), .dpi = dpi});
    }
    return strips;
}

bool SamePlace(const Strip& a, const Strip& b) {
    return a.edge == b.edge && a.monitor == b.monitor && a.dpi == b.dpi && EqualRect(&a.monitorRect, &b.monitorRect) &&
           EqualRect(&a.rect, &b.rect);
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
                                       [](HWINEVENTHOOK, DWORD, HWND w, LONG, LONG, DWORD, DWORD) { RaiseEdges(); SeeForeground(w); CharmsForeground(w); SwitcherForeground(w); StartForeground(w); SearchFlipForeground(w); }, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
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
    EndSearchFlip();
    const RAWINPUTDEVICE touch{HID_USAGE_PAGE_DIGITIZER, HID_USAGE_DIGITIZER_TOUCH_SCREEN, RIDEV_REMOVE, nullptr};
    RegisterRawInputDevices(&touch, 1, sizeof touch);
    g_app = nullptr;
}

void RefreshEdges() {
    if (!g_app) return;   // the mode is off
    if (g_gesture.strip >= 0) EndGesture(SwipeResult::Cancel);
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
    POINTER_INFO pi{};
    if (g_gesture.strip >= 0 && (GetPointerInfo(g_gesture.id, &pi) ? !(pi.pointerFlags & POINTER_FLAG_INCONTACT)
                                                                   : GetLastError() == ERROR_INVALID_PARAMETER))
        EndGesture(SwipeResult::Cancel);   // the finger has gone, and its up never came: nothing of the swipe may stay up
    for (Strip& s : g_strips)
        if (s.passthrough && StripShouldReturn(s.rect, s.dpi, 16.0f, cursor)) SetPassthrough(s, false);
}

void OnRawTouch() {   // this touch already has its target; the next one is ours
    g_lastTouchMs = GetTickCount64();
    for (Strip& s : g_strips) SetPassthrough(s, false);
}

void RaiseEdges() {
    const HWND switcher = SwitcherWindow();   // while it is open a swipe from the left does nothing, and its pictures reach to the edge
    for (const Strip& s : g_strips)
        SetWindowPos(s.hwnd, s.edge == Edge::Left && switcher ? switcher : HWND_TOPMOST, s.rect.left, s.rect.top, s.rect.right - s.rect.left,
                     s.rect.bottom - s.rect.top, SWP_NOACTIVATE);
}

bool TouchedLately() { return GetTickCount64() - g_lastTouchMs < 500; }

void SetRightStripWidth(float dip) {
    g_rightDip = dip;
    RefreshEdges();   // does nothing while the mode is off
}
