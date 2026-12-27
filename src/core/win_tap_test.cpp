// win_tap_test.cpp
#include <windows.h>
#include <initializer_list>
#include "check.h"
#include "win_tap.h"

int main() {
    WinTap w;
    CHECK(!w.OnKey(VK_LWIN, false, 0) && w.OnKey(VK_LWIN, true, 100));
    CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey(VK_LWIN, false, 300) && w.OnKey(VK_LWIN, true, 400));   // it repeats while it is held
    CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey(VK_LWIN, true, 501));                                  // held: Windows'
    CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey('E', false, 50) && !w.OnKey('E', true, 90) && !w.OnKey(VK_LWIN, true, 100));
    CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey(VK_RWIN, false, 50) && !w.OnKey(VK_RWIN, true, 90) && !w.OnKey(VK_LWIN, true, 100));
    CHECK(!w.OnKey('E', true, 0) && !w.OnKey(VK_LWIN, true, 10));                                        // never saw it pressed
    CHECK(!w.OnKey(VK_LWIN, false, 0)); w.Spoil(); CHECK(!w.OnKey(VK_LWIN, true, 100));
    CHECK(!w.OnKey(VK_RWIN, false, 200) && w.OnKey(VK_RWIN, true, 300));                                 // the next press counts again
    // The other one is still held, and repeats: not alone.
    CHECK(!w.OnKey(VK_LWIN, false, 0) && !w.OnKey(VK_RWIN, false, 10) && !w.OnKey(VK_LWIN, true, 20));
    CHECK(!w.OnKey(VK_RWIN, false, 30) && !w.OnKey(VK_RWIN, true, 40));

    {   // the release was never seen (Win+L: the lock screen has it): the next press counts
        WinTap l;
        CHECK(!l.OnKey(VK_LWIN, false, 0) && !l.OnKey('L', false, 50) && !l.OnKey('L', true, 90));
        CHECK(!l.OnKey(VK_LWIN, false, 5000) && l.OnKey(VK_LWIN, true, 5100));
    }
    {   // the same, and the next press is of the other Win key
        WinTap l;
        CHECK(!l.OnKey(VK_LWIN, false, 0) && !l.OnKey(VK_RWIN, false, 5000) && l.OnKey(VK_RWIN, true, 5100));
    }
    {   // the longest wait before the first repeat: still held
        WinTap h;
        for (const int t : {0, 1000, 1033, 1066}) CHECK(!h.OnKey(VK_LWIN, false, t));
        CHECK(!h.OnKey(VK_LWIN, true, 1100));
    }
    {   // held long: each repeat counts from the one before it
        WinTap h;
        CHECK(!h.OnKey(VK_LWIN, false, 0));
        for (int t = 500; t <= 3000; t += 33) CHECK(!h.OnKey(VK_LWIN, false, t));
        CHECK(!h.OnKey(VK_LWIN, true, 3010));
    }
}
