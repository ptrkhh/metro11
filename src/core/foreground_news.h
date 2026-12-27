#pragma once
#include <cstdint>
#include <utility>

// Which window has come to the front. Windows' event says so at once, but for some programs' windows only seconds later, when
// another one is in front again (measured 2026-12-27: 5 s). So the poll looks too: what it has seen twice and no event has
// told of is news. An event for another window than the one in front, when that one has been told of, is late: no news any more.
// Windows as numbers, 0: none.
class ForegroundNews {
public:
    explicit ForegroundNews(uintptr_t inFront = 0) : told_(inFront) {}
    // Both: true if the window is news.
    bool Event(uintptr_t w, uintptr_t inFront) {   // inFront: as it arrives
        seen_ = 0;   // the poll's two looks begin anew
        if (w != inFront && inFront == told_) return false;
        if (w == std::exchange(polled_, 0)) return false;
        told_ = w;
        return true;
    }
    bool Poll(uintptr_t inFront) {   // about every 50 ms
        const uintptr_t before = std::exchange(seen_, inFront);
        if (!inFront || inFront == told_ || inFront != before) return false;
        told_ = polled_ = inFront;
        return true;
    }

private:
    uintptr_t told_ = 0, seen_ = 0, polled_ = 0;   // the last that was news; what the last poll saw; told by a poll, its event still to come
};
