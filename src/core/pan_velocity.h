#pragma once
#include <cstdint>
#include <utility>
#include <vector>

// A finger's velocity when it lifts, in DIP per second: from the oldest of its positions within 100 ms of the newest,
// to the newest. 0 with fewer than two such positions.
class PanVelocity {
public:
    void Reset() { samples_.clear(); }
    void Add(float x, uint64_t ms);
    float Velocity() const;

private:
    std::vector<std::pair<float, uint64_t>> samples_;   // (x, time), oldest first; trimmed to the last 100 ms
};
