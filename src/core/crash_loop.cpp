#include "crash_loop.h"

bool IsCrashLoop(const std::vector<uint64_t>& t) {
    return t.size() >= kCrashLoopCrashes && t.back() - t[t.size() - kCrashLoopCrashes] <= kCrashLoopWindowMs;
}
