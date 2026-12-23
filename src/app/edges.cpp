#include "edges.h"
#include <shellscalingapi.h>
#include <hidusage.h>
#include <vector>
#include "charms.h"
#include "edge_geometry.h"
#include "files.h"
#include "look.h"
#include "mode.h"
#include "start.h"
#include "ui.h"

namespace {
struct Strip {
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

// The charms commit once the bar is half out (Windows 8.1 opened it then); the generic 120 DIP of Plan 1's
// recognizer is wider than the 86 DIP bar, so a quick swipe that slowed before lift-off fell back.
constexpr SwipeParams kCharmsSwipe{.commitDip = look::kBarWidth / 2};

struct Gesture {   // the one touch swipe in progress; strip < 0 when there is none
    int strip = -1;
    UINT32 id = 0;
    EdgeSwipe swipe{kCharmsSwipe};   // braces: its constructor is explicit, which Gesture{} would otherwise copy-initialise through
    float lastDip = 0;
    uint64_t lastMs = 0;
    uint64_t downMs = 0;
    bool begun = false, charms = false;   // it engaged; the charms took it
} g_gesture;

constexpr wchar_t kStripClass[] = L"metro11-strip";

void SetPassthrough(Strip& s, bool on) {
    if (s.passthrough == on) return;
    s.passthrough = on;
    const LONG_PTR ex = GetWindowLongPtrW(s.hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(s.hwnd, GWL_EXSTYLE, on ? ex | WS_EX_TRANSPARENT : ex & ~LONG_PTR(WS_EX_TRANSPARENT));
}

void EndGesture(SwipeResult r) {
    static constexpr const char* kResults[] = {"tap", "commit", "back", "cancel"};   // SwipeResult's order
    Log("edges: swipe %s, %.0f DIP in at most, released at %.0f, %llu ms", kResults[int(r)], double(g_gesture.swipe.MaxInward()), double(g_gesture.lastDip), static_cast<unsigned long long>(g_gesture.lastMs - g_gesture.downMs));
    if (g_gesture.charms) CharmsSwipeEnd(r);
    g_gesture = Gesture{};
}

void OnPointer(Strip& s, UINT msg, WPARAM wp) {
    Gesture& g = g_gesture;
    const int index = int(&s - g_strips.data());
    const UINT32 id = GET_POINTERID_WPARAM(wp);
    POINTER_INFO pi{};
    const bool info = GetPointerInfo(id, &pi) != FALSE;
    const bool mine = g.strip == index && g.id == id;
    if (mine && info) {
        g.lastDip = InwardDip(Edge::Right, s.monitorRect, s.dpi, pi.ptPixelLocation);
        g.lastMs = pi.dwTime;
    }
    switch (msg) {
    case WM_POINTERDOWN:
        if (!info) return;
        if (pi.pointerType == PT_TOUCH && g.strip >= 0) {   // a gesture whose finger is gone (its up never came): drop it
            POINTER_INFO old{};
            if (g.id == id || !GetPointerInfo(g.id, &old) || !(old.pointerFlags & POINTER_FLAG_INCONTACT))
                EndGesture(SwipeResult::Cancel);
        }
        if (pi.pointerType == PT_TOUCH && g.strip < 0) {
            g.strip = index;
            g.id = id;
            g.lastDip = InwardDip(Edge::Right, s.monitorRect, s.dpi, pi.ptPixelLocation);
            g.lastMs = pi.dwTime;
            g.downMs = pi.dwTime;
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
                const bool charms = CharmsSwipeBegin(s.monitor);
                if (g.strip != index) {   // the strips were rebuilt meanwhile: the gesture ended and s is gone
                    if (charms) CharmsSwipeEnd(SwipeResult::Cancel);
                    return;
                }
                g.charms = charms;
            }
            if (g.charms) CharmsSwipeTrack(float(pi.ptPixelLocation.x - s.monitorRect.left) * 96.0f / float(s.dpi));
        } else if (info && (pi.pointerType == PT_PEN || (pi.pointerType != PT_TOUCH && !ui::CursorSuppressed()))) {
            SetPassthrough(s, true);   // a hovering pen, or the mouse or touchpad (not moves Windows makes up while touch is in use)
        }
        return;
    default:   // WM_POINTERUP, WM_POINTERCAPTURECHANGED
        if (mine) EndGesture(g.swipe.Up(g.lastDip, g.lastMs));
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
}   // namespace

void StartEdges(HWND app) {
    if (g_app) return;
    g_app = app;
    static const bool registered = [app] {
        WNDCLASSW wc{};
        wc.lpfnWndProc = StripProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        wc.lpszClassName = kStripClass;
        RegisterPointerDeviceNotifications(app, FALSE);   // WM_POINTERDEVICECHANGE when a touchscreen comes or goes
        return RegisterClassW(&wc) != 0;
    }();
    if (!registered) Log("edges: can't register the strip class");
    const RAWINPUTDEVICE touch{HID_USAGE_PAGE_DIGITIZER, HID_USAGE_DIGITIZER_TOUCH_SCREEN, RIDEV_INPUTSINK, app};
    if (!RegisterRawInputDevices(&touch, 1, sizeof touch)) Log("edges: no raw touch input (error %lu)", GetLastError());
    g_foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                       [](HWINEVENTHOOK, DWORD, HWND w, LONG, LONG, DWORD, DWORD) { RaiseEdges(); CharmsForeground(w); StartForeground(w); }, 0, 0,
                                       WINEVENT_OUTOFCONTEXT);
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
    DestroyStrips();
    const auto live = RealWindowsSettings().readEdgeSwipes();
    if (!live || live->right) {   // ours would fight Windows' own right swipe
        Log("edges: Windows' right-edge swipe is on or unknown, so no strips");
        return;
    }
    UINT32 count = 0;
    GetPointerDevices(&count, nullptr);
    std::vector<POINTER_DEVICE_INFO> devices(count);
    if (count && !GetPointerDevices(&count, devices.data())) count = 0;
    for (UINT32 i = 0; i < count; ++i) {
        const HMONITOR m = devices[i].monitor;
        if (devices[i].pointerDeviceType != POINTER_DEVICE_TYPE_TOUCH || !m) continue;
        bool have = false;
        for (const Strip& s : g_strips) have = have || s.monitor == m;
        if (have) continue;   // two touch devices on one display
        Strip s;
        s.monitor = m;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        s.monitorRect = mi.rcMonitor;
        UINT dpiY = 96;
        GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &s.dpi, &dpiY);
        s.rect = StripRect(Edge::Right, s.monitorRect, s.dpi, g_rightDip);
        s.hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED, kStripClass, L"",
                                 WS_POPUP, s.rect.left, s.rect.top, s.rect.right - s.rect.left,
                                 s.rect.bottom - s.rect.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        SetLayeredWindowAttributes(s.hwnd, 0, 1, LWA_ALPHA);   // invisible; alpha 0 would let touch through too
        g_strips.push_back(s);
        ShowWindow(s.hwnd, SW_SHOWNOACTIVATE);
        Log("edges: strip on %ld,%ld-%ld,%ld at %u dpi", s.rect.left, s.rect.top, s.rect.right, s.rect.bottom, s.dpi);
    }
}

void PollEdges(POINT cursor) {
    for (Strip& s : g_strips)
        if (s.passthrough && StripShouldReturn(s.rect, s.dpi, 16.0f, cursor)) SetPassthrough(s, false);
}

void OnRawTouch() {   // this touch already has its target; the next one is ours
    g_lastTouchMs = GetTickCount64();
    for (Strip& s : g_strips) SetPassthrough(s, false);
}

void RaiseEdges() {
    for (const Strip& s : g_strips)
        SetWindowPos(s.hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool TouchedLately() { return GetTickCount64() - g_lastTouchMs < 500; }

void SetRightStripWidth(float dip) {
    g_rightDip = dip;
    RefreshEdges();   // does nothing while the mode is off
}
