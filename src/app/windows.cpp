#include "windows.h"
#include <dwmapi.h>
#include <algorithm>
#include <cwchar>
#include <iterator>
#include "launch.h"
#include "maximizer.h"
#include "start.h"
#include "ui.h"

namespace {
constexpr LONG kOverlapPx = 2;   // two snapped halves count as side by side if they overlap by no more than this
HWND g_wentTo = nullptr;         // GoTo's last

bool OnTop(HWND w) { return (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0; }

bool Switchable(HWND w) {   // Alt+Tab's rule
    wchar_t title[2] = L"";
    return (Candidate(w) || ((GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_APPWINDOW) && OnScreen(w) && !ui::IsOurs(w))) &&
           InternalGetWindowText(w, title, 2) > 0;   // doesn't ask the window, which may hang
}

bool Overlap(const RECT& a, const RECT& b) {
    RECT both{};
    return IntersectRect(&both, &a, &b) && both.right - both.left > kOverlapPx && both.bottom - both.top > kOverlapPx;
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
        const bool covered = std::any_of(above.begin(), above.end(), [&at](const RECT& r) { return Overlap(at, r); });
        if (!OnTop(w)) above.push_back(at);   // a small floating video hides no app
        return w != front && !covered && IsWindowArranged(w);
    });
    return all;
}

bool WindowsViewAt(POINT at) {
    const HWND front = GetForegroundWindow();
    if (!front || SwitchableOf(front)) return false;
    wchar_t name[32] = L"";
    GetClassNameW(front, name, int(std::size(name)));
    for (const wchar_t* c : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"})
        if (wcscmp(name, c) == 0) return false;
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
