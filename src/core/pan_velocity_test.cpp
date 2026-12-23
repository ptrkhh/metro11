#include "pan_velocity.h"
#include "check.h"

int main() {
    PanVelocity v;
    CHECK(v.Velocity() == 0);   // nothing yet
    v.Add(100, 1000);
    CHECK(v.Velocity() == 0);   // one sample is no velocity
    v.Add(95, 1010);
    CHECK(v.Velocity() == -500);   // 5 DIP left in 10 ms
    // only the last 100 ms count: a slow start, then a quick 30 DIP in 20 ms
    PanVelocity w;
    w.Add(0, 0);
    w.Add(10, 400);
    w.Add(20, 480);
    w.Add(50, 500);
    CHECK(w.Velocity() == 400);   // from the sample at 400 ms (the oldest within 100 ms of 500) to the newest
    w.Reset();
    CHECK(w.Velocity() == 0);
    // a finger that stopped before lifting has no velocity left
    PanVelocity still;
    still.Add(0, 0);
    still.Add(50, 50);
    still.Add(50, 300);
    CHECK(still.Velocity() == 0);
}
