#include "window_rules.h"
#include <windows.h>
#include <algorithm>
#include <iterator>
#include "same_text.h"

namespace {
// Shell windows that can look like main windows.
constexpr const wchar_t* kShellClasses[] = {
    L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd", L"Progman", L"WorkerW", L"Windows.UI.Core.CoreWindow",
    L"XamlExplorerHostIslandWindow", L"MultitaskingViewFrame", L"ForegroundStaging",
};
}   // namespace

bool IsExcluded(const std::wstring& exe, const std::vector<std::wstring>& exclusions) {
    return std::any_of(exclusions.begin(), exclusions.end(), [&](const std::wstring& e) { return SameText(e, exe); });
}

bool IsManaged(const WindowFacts& w, const std::vector<std::wstring>& exclusions) {
    const bool shell = std::any_of(std::begin(kShellClasses), std::end(kShellClasses),
                                   [&](const wchar_t* c) { return w.className == c; });
    const bool mainWindow = !w.owned && !w.toolWindow && w.maximizeBox;
    return w.visible && !w.cloaked && !w.child && w.sizable && (mainWindow || w.fileDialog) && !w.ours && !shell &&
           !IsExcluded(w.exe, exclusions);
}

bool NeedsMaximize(const WindowFacts& w, const std::vector<std::wstring>& exclusions) {
    return IsManaged(w, exclusions) && !w.minimized && !w.maximized && !w.arranged && !w.coversMonitor;
}

bool FightGuard::Allow(uintptr_t window, uint64_t nowMs) {
    if (gaveUp_.contains(window)) return false;
    std::vector<uint64_t>& times = attempts_[window];
    std::erase_if(times, [&](uint64_t t) { return nowMs - t > 5000; });
    if (times.size() >= 3) {
        gaveUp_.insert(window);
        attempts_.erase(window);
        return false;
    }
    times.push_back(nowMs);
    return true;
}

void FightGuard::Forget(uintptr_t window) {
    attempts_.erase(window);
    gaveUp_.erase(window);
}
