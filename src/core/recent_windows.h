#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// Which window a swipe in from the left brings, as in Windows 8.1: the one used before, and with swipes in quick
// succession the ones further back. A window is a number here (its HWND), 0 is Start.
class RecentWindows {
public:
    void Front(uintptr_t w, uint64_t nowMs);   // it came to the front, however
    // `open`, the one used last first; those never seen in front follow in the order they have (the Z order).
    std::vector<uintptr_t> Order(const std::vector<uintptr_t>& open, uint64_t nowMs);
    // `open` is always what is open now, so a window that has closed needs no notice.
    // What a swipe brings while `current` is in front; 0: there is nothing. It may be asked again: nothing changes
    // until Went.
    uintptr_t Previous(const std::vector<uintptr_t>& open, uintptr_t current, uint64_t nowMs);
    void Went(uintptr_t w, uint64_t nowMs);    // the swipe was made

private:
    void Top(uintptr_t w);
    void Stop();                    // the walk ends: where it ended counts as used, what was only passed doesn't
    void Expire(uint64_t nowMs);    // ... which it does by itself after a while at one place
    bool At(uintptr_t w) const;     // a swipe was made, and the walk is at w

    // ponytail: closed windows are never dropped (`open` may leave some out); a few numbers per window ever used.
    std::vector<uintptr_t> seen_;   // the most recently used first
    std::vector<uintptr_t> walk_;   // the order as the walk began, the current one first; empty: no walk
    size_t at_ = 0;
    std::optional<uint64_t> wentMs_;   // none: no swipe made yet in this walk
};
