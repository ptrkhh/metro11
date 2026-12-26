#pragma once
#include <cstdint>
#include <vector>

// Distances are DIPs measured inward from the edge; times are ms.
enum class Edge { Left, Right };
// Cancel: let go half way. Lost: nobody let go: Windows took the touch away, its end never came, or the strip went. Only
// edges.cpp says that, never EdgeSwipe.
enum class SwipeResult { Tap, Commit, Back, Cancel, Lost };

struct SwipeParams {
    float engageDip = 12.0f;      // inward travel before anything shows
    float commitDip = 120.0f;     // release at or beyond this commits
    float flickDipPerMs = 0.5f;   // inward release speed at or above this commits
    float backDip = 24.0f;        // engaged, then released within this of the edge: Back
    uint32_t tapMaxMs = 300;      // never engaged and this short or shorter: Tap
};

// Classifies one touch swipe from a screen edge. The thresholds were tried on the 2-in-1 and kept
// (docs/prototypes/edge-spike-findings.md).
class EdgeSwipe {
public:
    explicit EdgeSwipe(SwipeParams p = {});
    void Down(float inwardDip, uint64_t ms);
    void Move(float inwardDip, uint64_t ms);
    SwipeResult Up(float inwardDip, uint64_t ms);
    bool Engaged() const;     // inward travel has reached engageDip at some point
    float MaxInward() const;

private:
    struct Sample {
        float dip;
        uint64_t ms;
    };
    SwipeParams p_;
    std::vector<Sample> samples_;   // ponytail: whole gesture kept; grows ~4 KB/s while a finger rests
    uint64_t downMs_ = 0;
    float maxInward_ = 0;
    bool engaged_ = false;
};
