#include "recent_windows.h"
#include <algorithm>

namespace {
constexpr uint64_t kStayMs = 3000;   // this long at one place ends the walk

bool Has(const std::vector<uintptr_t>& v, uintptr_t w) { return std::find(v.begin(), v.end(), w) != v.end(); }
}

void RecentWindows::Front(uintptr_t w, uint64_t nowMs) {
    Expire(nowMs);
    if (At(w)) return;   // the walk's own swipe brought it
    // Before the first swipe is made, the one it begins from may come to the front again, as when the charms close under the
    // finger: the walk stays.
    if (wentMs_ || walk_.empty() || walk_[0] != w) Stop();
    Top(w);
}

std::vector<uintptr_t> RecentWindows::Order(const std::vector<uintptr_t>& open, uint64_t nowMs) {
    Expire(nowMs);
    std::vector<uintptr_t> order;
    for (const uintptr_t w : seen_)
        if (Has(open, w)) order.push_back(w);
    for (const uintptr_t w : open)
        if (!Has(seen_, w)) order.push_back(w);
    return order;
}

uintptr_t RecentWindows::Previous(const std::vector<uintptr_t>& open, uintptr_t current, uint64_t nowMs) {
    Expire(nowMs);
    if (!At(current)) {
        Stop();
        walk_ = Order(open, nowMs);
        std::erase(walk_, current);
        walk_.insert(walk_.begin(), current);
    }
    for (size_t k = 1; k < walk_.size(); ++k) {
        const uintptr_t w = walk_[(at_ + k) % walk_.size()];
        if (w && Has(open, w)) return w;
    }
    return 0;
}

void RecentWindows::Went(uintptr_t w, uint64_t nowMs) {
    const auto it = std::find(walk_.begin(), walk_.end(), w);
    if (it == walk_.end()) return;
    at_ = static_cast<size_t>(it - walk_.begin());
    wentMs_ = nowMs;
}

void RecentWindows::Top(uintptr_t w) {
    std::erase(seen_, w);
    seen_.insert(seen_.begin(), w);
}

void RecentWindows::Stop() {
    if (wentMs_) Top(walk_[at_]);
    walk_.clear();
    at_ = 0;
    wentMs_.reset();
}

void RecentWindows::Expire(uint64_t nowMs) {
    if (wentMs_ && nowMs - *wentMs_ >= kStayMs) Stop();
}

bool RecentWindows::At(uintptr_t w) const { return wentMs_ && walk_[at_] == w; }
