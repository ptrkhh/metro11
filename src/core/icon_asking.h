#pragma once
#include <algorithm>
#include <cstdint>

// When the programs are asked for their icons (tray_host.cpp): once for each new Explorer, and again after it has missed
// something, or we have. If that happens every time, they must not be asked over and over: each further asking because of a
// miss waits twice as long, up to 5 minutes; after 10 minutes without a miss it is a second again. Times in milliseconds.
class IconAsking {
public:
    void NewExplorer(uint64_t now) {
        *this = {};
        due_ = now + kFirst;
    }
    // explorer: it was Explorer that missed it, not only us.
    void Missed(uint64_t now, bool explorer = true) {   // the wait is from the first miss since the last asking, but the last one is a second ago
        if (now - lastMiss_ >= kForget) wait_ = kFirst;
        due_ = std::max(missed_ ? due_ : now + wait_, now + kFirst);
        lastMiss_ = now;
        missed_ = true;
        explorer_ |= explorer;
    }
    bool Due(uint64_t now) const { return due_ && now >= due_; }
    void Later(uint64_t now) { due_ = now + kFirst; }   // it was due, but Explorer can't take them yet
    void Asked() {
        if (missed_) wait_ = std::min(2 * wait_, kMost);
        missed_ = explorer_ = false;
        due_ = 0;
    }
    bool Missing() const { return explorer_; }   // Explorer lacks something, and the programs weren't asked since

private:
    static constexpr uint64_t kFirst = 1000, kMost = 5 * 60 * 1000, kForget = 10 * 60 * 1000;
    uint64_t due_ = 0, wait_ = kFirst, lastMiss_ = 0;   // due_ 0: never
    bool missed_ = false, explorer_ = false;
};
