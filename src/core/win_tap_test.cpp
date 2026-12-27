// win_tap_test.cpp
#include <windows.h>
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
}
