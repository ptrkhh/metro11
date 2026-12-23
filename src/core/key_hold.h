#pragma once
#include <cstdint>
#include <mutex>
#include <vector>

struct HeldKey {   // one press or release of a real key
    uint16_t vk, scan;
    bool extended, up;
};

// Real keys, kept back in order while Windows Search opens (typing.h). OnKey and Expire are called by the hook's thread,
// the rest by the UI thread. To send the keys on without a later one overtaking them: Take and send, until EndIfEmpty.
class KeyHold {
public:
    static constexpr uint64_t kLongest = 2500;   // ms; then the holding ends by itself

    // Win must not be down when this is called.
    void Start(uint64_t now) {
        std::lock_guard l(lock_);
        holding_ = true;
        since_ = now;
        held_.clear();
        // From here on Win is what the real keys say. The live state would be wrong while our own Win + S is going in: a
        // letter typed at that moment would count as pressed with Win, and be let through.
        win_ = false;
        for (int vk : {0x10, 0x11, 0x12, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5}) withWin_[vk] = false;
    }

    // Every real key, also while none are held. True: held, so Windows must not get it now.
    bool OnKey(HeldKey k, uint64_t now) {
        std::lock_guard l(lock_);
        if (k.vk == 0x5B || k.vk == 0x5C) {   // Win itself is never held
            win_ = !k.up;
            return false;
        }
        // Nor is what is pressed with Win, and then its release isn't either: the hook in keys.cpp waits for that one.
        bool& withWin = withWin_[k.vk & 0xFF];
        if (!k.up) withWin = win_;
        if (withWin) {
            if (k.up) withWin = false;
            return false;
        }
        if (holding_) held_.push_back(k);
        if (holding_ && !k.up) lastPress_ = k.vk == 0x0D ? 0 : now;   // Enter ends the word
        return holding_;
    }

    // When the last press that was held came; 0: none ever, or it was Enter.
    uint64_t LastPress() {
        std::lock_guard l(lock_);
        return lastPress_;
    }

    // What is held so far, in order. The holding goes on. False: it had ended by itself.
    bool Take(std::vector<HeldKey>& out) {
        std::lock_guard l(lock_);
        out.clear();
        out.swap(held_);
        return holding_;
    }

    // Ends the holding if nothing came since the last Take. True: it is over.
    bool EndIfEmpty() {
        std::lock_guard l(lock_);
        if (held_.empty()) holding_ = false;
        return !holding_;
    }

    // Ends a holding that has lasted too long; `out` is then what was held, else empty. True: none is on any more.
    bool Expire(uint64_t now, std::vector<HeldKey>& out) {
        std::lock_guard l(lock_);
        out.clear();
        if (holding_ && now >= since_ + kLongest) {
            holding_ = false;
            out.swap(held_);
        }
        return !holding_;
    }

private:
    std::mutex lock_;
    std::vector<HeldKey> held_;
    bool holding_ = false, win_ = false;
    bool withWin_[256] = {};
    uint64_t since_ = 0, lastPress_ = 0;
};

// How long the typed text waits for Windows Search. Look comes every 10 ms or so, with whose window is in front.
class SearchWait {
public:
    enum Front { Search, Another, Ours };   // Another: another program's. Ours: also when no window is
    enum Answer { Wait, Send, TooLate, Elsewhere };

    void Start(uint64_t now) {
        since_ = now;
        another_ = 0;
    }

    Answer Look(Front front, uint64_t now) {
        if (front == Search) return Send;
        if (front == Ours) another_ = 0;
        else if (!another_) another_ = now;
        if (another_ && now - another_ >= 300) return Elsewhere;   // the user types there: the keys aren't ours to hold
        return now - since_ >= 2000 ? TooLate : Wait;   // before the holding ends by itself (KeyHold::kLongest)
    }

private:
    uint64_t since_ = 0, another_ = 0;   // another_: when another program came in front, or 0
};

// A word whose beginning was dropped: its rest is ignored, or it would be searched for alone. It ends once no character
// has come for a second, or with Enter, which is ignored too.
class RestOfWord {
public:
    void Begin(uint64_t lastKey) { until_ = lastKey + 1000; }   // a second or more ago: there is no rest
    void Forget() { until_ = 0; }
    bool Covers(uint64_t now) const { return now < until_; }
    bool OnChar(uint64_t now, wchar_t c) {   // true: ignore it
        if (!Covers(now)) return false;
        if (c == L'\r' || c == L'\n') Forget();
        else Begin(now);
        return true;
    }

private:
    uint64_t until_ = 0;
};
