// page_swipe_test.cpp
#include "page_swipe.h"
#include "check.h"

int main() {
    CHECK(SwipeShare(0, 240, 960) == 0.25f && SwipeShare(1, -240, 960) == 0.75f);
    CHECK(SwipeShare(0, -100, 960) == 0 && SwipeShare(1, 100, 960) == 1);   // not past the ends
    CHECK(SwipeEndsOnApps(0.1f, 500) && !SwipeEndsOnApps(0.9f, -500));      // a flick decides
    CHECK(!SwipeEndsOnApps(0.4f, 499) && SwipeEndsOnApps(0.6f, -499));      // else the nearer page
    CHECK(SwipeEndsOnApps(0.5f, 0));
}
