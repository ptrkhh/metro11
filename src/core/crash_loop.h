#pragma once
#include <cstdint>
#include <vector>

// The watchdog gives up after 3 crashes within 5 minutes (spec section 8).
inline constexpr size_t kCrashLoopCrashes = 3;
inline constexpr uint64_t kCrashLoopWindowMs = 5 * 60 * 1000;
// crashTimesMs ascending. True once the last kCrashLoopCrashes of them fit within kCrashLoopWindowMs.
bool IsCrashLoop(const std::vector<uint64_t>& crashTimesMs);
