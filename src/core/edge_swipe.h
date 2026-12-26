#pragma once
#include <cstdint>
#include <vector>

// Distances are DIPs measured inward from the edge; times are ms.
enum class Edge { Left, Right, Top };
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

inline constexpr float kCardCommitDip = 80;   // from the left edge: let go so far in, the window before comes

// A finger that swiped in from the left edge and turns back to it brings the switcher's strip along: the nearer it is, the more
// of it shows, both ways, as often as the finger turns.
class SwipeReturn {
public:
    void Move(float x, bool paused);   // DIPs from the edge; whether it has paused (SwipePause)
    // It has been kCardCommitDip in, and then come back by 12 DIP, or paused nearer than that: the strip comes from here on.
    bool Turned() const { return turned_; }
    // How much of a strip so wide shows: none at its own width from the edge, all of it at SwipeParams' backDip. After a pause
    // none from kCardCommitDip on: the window goes to its place from there, and the outline says so.
    float Share(float strip) const;
    SwipeResult Up(SwipeResult result) const;   // what letting go there does, instead of `result`: once turned, nearer than kCardCommitDip is Back

private:
    float x_ = 0, max_ = 0;
    bool turned_ = false, paused_ = false;
};

// When a finger that swiped in has paused: from then on the place where it lets go decides, and no longer how it moved. It
// has when it stays within 12 DIP for 300 ms, further in than SwipeParams' backDip: resting at the edge first is no pause.
class SwipePause {
public:
    void Move(float x, float y, uint64_t ms);   // DIPs from the edge, and down
    // Often: a finger at rest says nothing. inputWaiting: it may have moved on already, so nothing is decided. True: it has paused
    bool Look(uint64_t ms, bool inputWaiting);
    bool Paused() const { return paused_; }

private:
    float x_ = 0, y_ = 0, restX_ = 0, restY_ = 0;   // where it is; where it has been near since since_
    uint64_t since_ = 0;
    bool paused_ = false;
};
