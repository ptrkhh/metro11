#include "picture.h"
#include <dcomp.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <thread>
#include <utility>
#include <vector>
#include "files.h"
#include "windows.h"

namespace {
using Clock = std::chrono::steady_clock;
struct Running {
    std::function<bool(double ms)> step;
    Clock::time_point start;
};
std::vector<Running> g_running;
HWND g_window = nullptr;    // gets one message per frame
HANDLE g_wanted = nullptr;  // set while anything runs; the thread sleeps otherwise
std::atomic<bool> g_posted = false;   // the message is on its way, or being handled: no second one
constexpr UINT kFrameMessage = WM_APP;
constexpr int kRenewFrames = 6;   // about 100 ms

void WaitForFrames() {   // on a thread of its own, for as long as the app
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);   // it hardly does anything, and late it costs a frame or two when the PC is busy
    for (;;) {
        WaitForSingleObject(g_wanted, INFINITE);
        // With the display off it fails at once. The steps go on all the same: they must come to their end.
        if (DCompositionWaitForCompositorClock(0, nullptr, 100) != WAIT_OBJECT_0) Sleep(16);
        if (!g_posted.exchange(true) && !PostMessageW(g_window, kFrameMessage, 0, 0)) g_posted = false;
    }
}

// Logs what holds up a frame. Windows' calls for a picture take 0.1 ms together, but on the device a step with nothing else in
// it has taken 26-40 ms now and then, and no test has.
class Slow {
public:
    void After(const char* what) {   // since the last time, or the beginning
        const auto now = Clock::now();
        const double ms = std::chrono::duration<double, std::milli>(now - std::exchange(last_, now)).count();
        if (ms > 8) Log("picture: %.1f ms for %s", ms, what);
    }

private:
    Clock::time_point last_ = Clock::now();
};

LRESULT CALLBACK FrameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg != kFrameMessage) return DefWindowProcW(hwnd, msg, wp, lp);
    for (Running& r : std::exchange(g_running, {}))   // what a step starts runs from the next frame on
        if (r.step(std::chrono::duration<double, std::milli>(Clock::now() - r.start).count())) g_running.push_back(std::move(r));
    if (g_running.empty()) ResetEvent(g_wanted);
    g_posted = false;
    return 0;
}
}   // namespace

LivePicture::LivePicture(HWND layer, HWND source) : layer_(layer), source_(source) {
    const HRESULT hr = DwmRegisterThumbnail(layer, source, &thumbnail_);
    if (FAILED(hr)) Log("picture: Windows gives none of the window (0x%08lx)", static_cast<unsigned long>(hr));
}

LivePicture::~LivePicture() {
    if (thumbnail_) DwmUnregisterThumbnail(thumbnail_);
}

SIZE LivePicture::Source() const {
    SIZE size{};
    if (!thumbnail_ || FAILED(DwmQueryThumbnailSourceSize(thumbnail_, &size))) return {};
    return size;
}

void LivePicture::Place(const RECT& px, BYTE opacity) {
    Slow slow;
    // The size is the visible frame's, but the source rectangle counts from the window's own corner, which is further out by
    // its invisible borders. Without one, a maximized window that draws its own frame (Edge) is off by its borders (measured).
    const SIZE size = Source();
    slow.After("its size");
    if (size.cx <= 0 || size.cy <= 0) return;   // the source has closed, and the picture has gone with it
    RECT window{};
    WINDOWPLACEMENT placement{sizeof placement};
    GetWindowRect(source_, &window);
    GetWindowPlacement(source_, &placement);
    const RECT frame = VisibleFrame(source_);
    slow.After("where the window is");
    POINT from{frame.left - window.left, frame.top - window.top};
    // A minimized window's rectangles, which it keeps for a moment after it is restored, are those of its icon. The borders
    // are the same all the same, but for a maximized one: that sticks out of the screen by all of them.
    const bool icon = IsIconic(source_) || std::abs(frame.right - frame.left - size.cx) > 2 || std::abs(frame.bottom - frame.top - size.cy) > 2;
    if (icon && (IsZoomed(source_) || (IsIconic(source_) && (placement.flags & WPF_RESTORETOMAXIMIZED)))) {
        // ponytail: in the window's own DPI, so 1-2 px off for a program that Windows scales, until it is restored
        RECT border{};
        AdjustWindowRectExForDpi(&border, DWORD(GetWindowLongPtrW(source_, GWL_STYLE)), FALSE,
                                 DWORD(GetWindowLongPtrW(source_, GWL_EXSTYLE)), GetDpiForWindow(source_));
        from = {-border.left, -border.left};
    }
    // A thumbnail made of a minimized window, or in the first moments after it is restored, stays where it is, though DWM still
    // answers S_OK (measured with ordinary frames). When DWM is done shows nowhere: so there is a new one in each of the first
    // frames. The old one goes last.
    HTHUMBNAIL old = nullptr, fresh = nullptr;
    if (icon) {
        renew_ = kRenewFrames;
    } else if (renew_ > 0) {
        --renew_;
        if (SUCCEEDED(DwmRegisterThumbnail(layer_, source_, &fresh))) old = std::exchange(thumbnail_, fresh);
        slow.After("a new one");
    }
    DWM_THUMBNAIL_PROPERTIES p{};
    p.dwFlags = DWM_TNP_VISIBLE | DWM_TNP_OPACITY | DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE;
    p.fVisible = TRUE;
    p.opacity = opacity;
    p.rcDestination = px;
    const float w = float(px.right - px.left), h = float(px.bottom - px.top);
    const float scale = std::max(w / float(size.cx), h / float(size.cy));
    p.rcSource = {from.x, from.y, from.x + std::min(size.cx, std::lround(w / scale)), from.y + std::min(size.cy, std::lround(h / scale))};
    DwmUpdateThumbnailProperties(thumbnail_, &p);   // fails once the source has closed: the picture is gone then
    if (old) DwmUnregisterThumbnail(old);
    slow.After("moving it");
}

bool EveryFrame(std::function<bool(double ms)> step) {
    static bool ready = false;
    if (!ready) {   // what failed is tried again the next time
        WNDCLASSW wc{};
        wc.lpfnWndProc = FrameProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"metro11-frames";
        RegisterClassW(&wc);
        if (!g_window) g_window = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
        if (g_window && !g_wanted) g_wanted = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!g_window || !g_wanted) {
            Log("picture: no frame clock (error %lu)", GetLastError());
            return false;
        }
        std::thread(WaitForFrames).detach();
        ready = true;
    }
    g_running.push_back({std::move(step), Clock::now()});
    SetEvent(g_wanted);
    return true;
}

bool PointerInputWaiting() { return HIWORD(GetQueueStatus(QS_MOUSE | QS_TOUCH | QS_POINTER)) != 0; }
