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
constexpr int kNearlyPx = 8;         // "a few pixels less" of IsFullSize
constexpr uint64_t kSettleMs = 1000;

long long Uncovered(const RECT& r, const RECT* above, size_t n) {   // so many of its pixels lie under none of these
    for (; n; ++above, --n) {
        RECT in{};
        if (!IntersectRect(&in, &r, above)) continue;
        const auto rest = [&](const RECT& part) { return Uncovered(part, above + 1, n - 1); };   // of `r` around that one
        return rest({r.left, r.top, r.right, in.top}) + rest({r.left, in.bottom, r.right, r.bottom}) +
               rest({r.left, in.top, in.left, in.bottom}) + rest({in.right, in.top, r.right, in.bottom});
    }
    return static_cast<long long>(r.right - r.left) * (r.bottom - r.top);
}
}   // namespace

bool IsFullSize(const RECT& window, const RECT& work) {
    return window.right - window.left >= work.right - work.left - kNearlyPx &&
           window.bottom - window.top >= work.bottom - work.top - kNearlyPx;
}

bool IsCovered(const RECT& window, const std::vector<RECT>& above) {
    return 2 * Uncovered(window, above.data(), above.size()) < Uncovered(window, nullptr, 0);
}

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

MaximizeStep FightGuard::Look(uintptr_t window, uint64_t nowMs, SIZE shrunk) {
    if (GaveUp(window, shrunk)) return MaximizeStep::Leave;
    Memory& m = windows_[window];
    const bool isShrunk = shrunk.cx != 0;
    if (isShrunk && !m.shrunk && nowMs >= m.waitUntil) m.waitUntil = nowMs + kSettleMs;
    m.shrunk = isShrunk;
    if (nowMs < m.waitUntil) return MaximizeStep::LookLater;
    if (isShrunk) {
        std::erase_if(m.tries, [&](uint64_t t) { return nowMs - t > 60000; });
        const bool limited = shrunk.cx == m.before.cx && shrunk.cy == m.before.cy;
        if (limited || m.tries.size() >= 3) {
            m.left = true;
            return MaximizeStep::GiveUp;
        }
        m.tries.push_back(nowMs);
    } else if (!Allow(window, nowMs)) {
        return MaximizeStep::GiveUp;
    }
    m.waitUntil = nowMs + kSettleMs;
    m.before = shrunk;
    return MaximizeStep::Maximize;
}

void FightGuard::Full(uintptr_t window) {
    const auto it = windows_.find(window);
    if (it == windows_.end()) return;
    it->second.shrunk = false;
    it->second.before = {};
}

bool FightGuard::GaveUp(uintptr_t window, SIZE shrunk) const {
    const auto it = windows_.find(window);
    return gaveUp_.contains(window) || (shrunk.cx && it != windows_.end() && it->second.left);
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
    windows_.erase(window);
    attempts_.erase(window);
    gaveUp_.erase(window);
}
