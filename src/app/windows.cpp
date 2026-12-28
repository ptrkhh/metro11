#include "windows.h"
#include <dwmapi.h>
#include <shellscalingapi.h>
#include <algorithm>
#include <cwchar>
#include <iterator>
#include "launch.h"
#include "maximizer.h"
#include "start.h"
#include "ui.h"
#include "window_rules.h"

namespace {
HWND g_wentTo = nullptr;   // GoTo's last

bool OnTop(HWND w) { return (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; }

bool Switchable(HWND w) {   // Alt+Tab's rule
    wchar_t title[2] = L"";
    return (Candidate(w) || ((GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_APPWINDOW) && OnScreen(w) && !ui::IsOurs(w))) &&
           InternalGetWindowText(w, title, 2) > 0;   // doesn't ask the window, which may hang
}
}   // namespace

bool OnScreen(HWND w) {
    DWORD cloaked = 0;
    return IsWindowVisible(w) && (FAILED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) || cloaked == 0);
}

bool Candidate(HWND w) {
    return OnScreen(w) && !GetWindow(w, GW_OWNER) && !ui::IsOurs(w) && !(GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW);
}

std::vector<HWND> SwitchableWindows() {
    std::vector<HWND> all;
    EnumWindows(
        [](HWND w, LPARAM lp) -> BOOL {
            if (Switchable(w)) reinterpret_cast<std::vector<HWND>*>(lp)->push_back(w);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&all));
    return all;
}

HWND SwitchableOf(HWND w) {
    for (w = GetAncestor(w, GA_ROOT); w; w = GetWindow(w, GW_OWNER))   // the nearest: an owned window can be one itself
        if (Switchable(w)) return w;
    return nullptr;
}

HWND WindowInFront() {
    if (StartOpen()) return nullptr;
    // Right after GoTo there can be no foreground window for a moment (a slow or hung app): it is the one gone to then.
    // ponytail: also if there is none for another reason, long after; it lasts milliseconds
    const HWND front = GetForegroundWindow();
    if (const HWND w = SwitchableOf(front ? front : g_wentTo)) return w;
    for (const HWND w : SwitchableWindows())
        if (!IsIconic(w) && !OnTop(w)) return w;
    return nullptr;
}

std::vector<HWND> OutOfSight() {
    std::vector<HWND> all = SwitchableWindows();
    if (StartOpen()) return all;
    const HWND front = WindowInFront();
    std::vector<RECT> above;
    std::erase_if(all, [&](HWND w) {   // from the top down
        if (IsIconic(w)) return false;
        const RECT at = VisibleFrame(w);
        const bool inSight = w != front && IsWindowArranged(w) && !IsCovered(at, above);
        if (!OnTop(w)) above.push_back(at);   // a small floating video hides no app
        return inSight;
    });
    return all;
}

bool IsView(HWND w) {
    if (!w || SwitchableOf(w)) return false;
    wchar_t name[32] = L"";
    GetClassNameW(w, name, int(std::size(name)));
    for (const wchar_t* c : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"})
        if (wcscmp(name, c) == 0) return false;
    return true;
}

bool WindowsViewAt(POINT at) {
    const HWND front = GetForegroundWindow();
    if (!IsView(front)) return false;
    const RECT r = VisibleFrame(front);
    return PtInRect(&r, at) != FALSE;
}

bool HasPicture(HWND w) {
    const RECT at = VisibleFrame(w);
    return IsIconic(w) || !IsRectEmpty(&at);
}

RECT VisibleFrame(HWND w) {
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(w, &r);
    return r;
}

RecentWindows& Recent() {
    static RecentWindows recent;
    return recent;
}

void SeeForeground(HWND w) {
    // A window can come to the front before it counts as one: a starting Store app's is cloaked, and has no title. The next
    // time the front changes, or a swipe asks, it does.
    static HWND early = nullptr;
    for (const HWND seen : {early, w})
        if (const HWND s = SwitchableOf(seen)) Recent().Front(uintptr_t(s), GetTickCount64());
    early = SwitchableOf(w) ? nullptr : w;
}

HWND PreviousWindow() {
    SeeForeground(GetForegroundWindow());
    std::vector<uintptr_t> open;
    for (const HWND w : OutOfSight())
        if (HasPicture(w)) open.push_back(uintptr_t(w));
    return HWND(Recent().Previous(open, uintptr_t(WindowInFront()), GetTickCount64()));
}

bool MoveTo(HWND w, HMONITOR monitor) {
    const HMONITOR from = MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST);   // of a minimized one: where it was before
    WINDOWPLACEMENT p{sizeof p};
    MONITORINFO was{sizeof was}, mi{sizeof mi};
    RECT r{};
    if (from == monitor || !GetWindowPlacement(w, &p) || !GetWindowRect(w, &r) || !GetMonitorInfoW(from, &was) || !GetMonitorInfoW(monitor, &mi)) return false;
    const RECT &old = was.rcWork, &work = mi.rcWork;
    const auto there = [&](const RECT& a) {   // as far from the top left as before, and all of it on the screen
        const LONG wide = std::min(a.right - a.left, work.right - work.left), high = std::min(a.bottom - a.top, work.bottom - work.top);
        const LONG x = std::clamp(work.left + a.left - old.left, work.left, work.right - wide), y = std::clamp(work.top + a.top - old.top, work.top, work.bottom - high);
        return RECT{x, y, x + wide, y + high};
    };
    const bool icon = IsIconic(w) != FALSE;
    if (icon || IsZoomed(w)) {
        p.rcNormalPosition = there(p.rcNormalPosition);   // else it would go back to the old monitor as it is restored
        OffsetRect(&p.rcNormalPosition, mi.rcMonitor.left - work.left, mi.rcMonitor.top - work.top);   // in "workspace coordinates", as in maximizer.cpp
        p.flags = WPF_ASYNCWINDOWPLACEMENT | (p.flags & WPF_RESTORETOMAXIMIZED);   // async, here and below: a hung app can't block us
        p.showCmd = icon ? SW_SHOWMINNOACTIVE : SW_SHOWMAXIMIZED;
        p.ptMaxPosition = {-1, -1};
        if (!SetWindowPlacement(w, &p)) return false;
        if (icon) return true;
        // That alone leaves a maximized one where it is. It overhangs the work area by its frame, if it has one.
        UINT dpi = 96, dpiY = 96;
        GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi, &dpiY);
        const int over = r.left < old.left ? GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi) : 0;
        r = work;
        InflateRect(&r, over, over);
    } else {
        if (r.left <= was.rcMonitor.left && r.top <= was.rcMonitor.top && r.right >= was.rcMonitor.right && r.bottom >= was.rcMonitor.bottom) return false;
        r = there(r);
    }
    return SetWindowPos(w, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS) != FALSE;
}

HWND OpenDialog(HWND w) {
    const HWND popup = GetLastActivePopup(w);
    return popup != w && !IsIconic(w) && IsWindowVisible(popup) && SwitchableOf(popup) == w ? popup : nullptr;
}

bool GoTo(HWND w, bool restore) {
    ForgetSearch();   // right before: the foreground may change within SwitchTo
    const HWND dialog = OpenDialog(w);   // with one open, the window itself doesn't react
    if (SwitchTo(dialog ? dialog : w, ExeName(w), restore) != Switched::Yes) return false;
    g_wentTo = w;
    CloseStart(true);   // losing the foreground closes it too, but not at once while Windows' question about an app is open
    return true;
}
