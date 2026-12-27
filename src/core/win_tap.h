#pragma once
#include <cstdint>

// Was the Windows key pressed alone and let go? The hook's thread only.
class WinTap {
public:
    static constexpr uint64_t kLongest = 500;   // ms: held longer, it is Windows'

    // A held key repeats within this (the repeat delay is at most 1 s), until another key is pressed.
    static constexpr uint64_t kRepeatsWithin = 1100;

    // Every real key. True: Win was let go just now, after a press of Win alone.
    bool OnKey(uint16_t vk, bool up, uint64_t now) {
        if (vk != 0x5B && vk != 0x5C) {   // VK_LWIN, VK_RWIN
            if (!up) alone_ = false;
            return false;
        }
        const unsigned win = vk == 0x5B ? 1 : 2;
        if (!up) {
            // No repeat for that long: its release was never seen (Win+L: the lock screen has it). Forget it.
            if (down_ && now - last_ > kRepeatsWithin) down_ = 0;
            last_ = now;
            if (!down_) {
                alone_ = true;
                since_ = now;
            } else if (!(down_ & win)) {
                alone_ = false;   // both
            }
            down_ |= win;
            return false;
        }
        if (!(down_ & win)) return false;   // never saw it pressed
        down_ &= ~win;
        return !down_ && alone_ && now - since_ <= kLongest;
    }

    void Spoil() { alone_ = false; }   // it isn't alone: a key was down already as it was pressed

private:
    unsigned down_ = 0;   // which of the two
    bool alone_ = false;
    uint64_t since_ = 0, last_ = 0;   // the first and the last press of a Win key
};
