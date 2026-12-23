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
    bool OnKey(HeldKey k) {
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
        return holding_;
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
    uint64_t since_ = 0;
};
