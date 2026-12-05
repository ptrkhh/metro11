#include "check.h"
#include "crash_loop.h"

int main() {
    constexpr uint64_t s = 1000;
    CHECK(!IsCrashLoop({}));
    CHECK(!IsCrashLoop({0, 10 * s}));
    CHECK(IsCrashLoop({0, 10 * s, 20 * s}));
    CHECK(IsCrashLoop({0, 150 * s, 300 * s}));            // exactly 5 minutes
    CHECK(!IsCrashLoop({0, 150 * s, 301 * s}));
    CHECK(IsCrashLoop({0, 400 * s, 450 * s, 500 * s}));   // the last three count
}
