// icon_asking_test.cpp
#include "check.h"
#include "icon_asking.h"

namespace {
constexpr uint64_t kSecond = 1000, kMinute = 60 * kSecond;

// Asks as soon as it is due, from `now` on. Returns how long that took, and moves `now` there.
uint64_t Wait(IconAsking& a, uint64_t& now) {
    const uint64_t start = now;
    while (!a.Due(now)) {
        now += 100;
        CHECK(now - start < 60 * kMinute);
    }
    a.Asked();
    return now - start;
}
}

int main() {
    uint64_t now = 5 * kMinute;   // since the PC started
    IconAsking a;
    CHECK(!a.Due(now) && !a.Missing());

    // a new Explorer: once, after a second
    a.NewExplorer(now);
    CHECK(!a.Due(now + 999) && a.Due(now + 1000) && !a.Missing());
    CHECK(Wait(a, now) == kSecond && !a.Due(now + 60 * kMinute));

    // it misses something after every asking: 1, 2, 4 s ... 5 minutes
    for (const uint64_t s : {1, 2, 4, 8, 16, 32, 64, 128, 256, 300, 300, 300}) {
        now += 2 * kSecond;
        a.Missed(now);
        CHECK(a.Missing() && Wait(a, now) == s * kSecond && !a.Missing());
    }

    // the last miss was five minutes ago. Nine minutes without one: still 5 minutes. Ten: from a second again
    now += 4 * kMinute;
    a.Missed(now);
    CHECK(Wait(a, now) == 5 * kMinute);
    now += 5 * kMinute;
    a.Missed(now);
    CHECK(Wait(a, now) == kSecond);
    a.Missed(now);
    CHECK(Wait(a, now) == 2 * kSecond);

    // a new Explorer: from a second again, whatever was missed
    a.Missed(now);
    a.NewExplorer(now);
    CHECK(!a.Missing() && Wait(a, now) == kSecond);
    a.Missed(now);
    CHECK(Wait(a, now) == kSecond);

    // several misses: from the first one, but not within a second of the last
    a.Missed(now);                    // 2 s from here
    a.Missed(now + 500);
    CHECK(!a.Due(now + 1999) && a.Due(now + 2000));
    a.Missed(now + 1900);
    CHECK(!a.Due(now + 2899) && a.Due(now + 2900));

    // only we missed something: asked for as well, but Explorer lacks nothing
    IconAsking ours;
    ours.Missed(now, false);
    CHECK(!ours.Missing() && !ours.Due(now + 999) && ours.Due(now + 1000));
    ours.Missed(now);
    ours.Missed(now, false);
    CHECK(ours.Missing());
    ours.Asked();
    CHECK(!ours.Missing());

    // Explorer doesn't answer yet: a second later, and that isn't an asking
    a.Later(now + 2900);
    CHECK(a.Missing() && !a.Due(now + 3899) && a.Due(now + 3900));
    now += 3900;
    a.Asked();
    a.Missed(now);
    CHECK(Wait(a, now) == 4 * kSecond);
}
