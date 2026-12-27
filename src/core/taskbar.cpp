#include "taskbar.h"
#include <cwchar>
#include <iterator>

HWND FindTaskbar() {
    // Another program can have a window of this class too, for what ours is for: were it taken for Explorer's, the two could
    // pass each message to each other. Explorer's is of the process that has the desktop, once that is there.
    const auto processOf = [](HWND w) {
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        return pid;
    };
    const DWORD shell = processOf(GetShellWindow());
    // A second look before saying no: between two steps of the first, Explorer's can have been raised above ours.
    for (int look = 0; look < 2; ++look) {
        for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Shell_TrayWnd", nullptr)) != nullptr;) {
            if (shell && processOf(w) != shell) continue;
            wchar_t title[std::size(kIconsWindowName) + 1] = L"";   // one longer: a title that only begins like ours isn't ours
            InternalGetWindowText(w, title, int(std::size(title)));
            if (wcscmp(title, kIconsWindowName) != 0) return w;
        }
    }
    return nullptr;
}

void ShowTaskbars(bool show) {
    const auto set = [show](HWND w) {
        if ((IsWindowVisible(w) != FALSE) == show) return;
        SetWindowPos(w, show ? HWND_TOPMOST : HWND_BOTTOM, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS | (show ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    };
    if (const HWND w = FindTaskbar()) set(w);
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Shell_SecondaryTrayWnd", nullptr)) != nullptr;) set(w);
}
