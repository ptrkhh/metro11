#pragma once

// The right corners for the mouse, touchpad and pen (spec 9.3), as in Windows 8.1: reaching the top or bottom
// corner shows the charms hint; sliding from there along the edge opens the bar; leaving the bar's column hides
// either. Distances are DIPs. Fed with cursor samples about every 50 ms.
enum class CornerEvent { None, Hint, Open, Hide };

struct CornerParams {
    float cornerDip = 8;   // this close to the top or bottom is the corner
    float slideDip = 24;   // travel along the edge, from where the hint showed, that opens the bar
    float edgeDip = 8;     // ... counted while the cursor is this close to the right edge
    float barDip = 86;     // further than this from the right edge, the hint or the bar goes
};

class HotCorner {
public:
    explicit HotCorner(CornerParams p = {});
    // fromRight: distance from the monitor's last pixel column in DIPs, exactly 0 on it (only that column is the
    // corner). y: from its top. outer: nothing lies beyond this right edge (a corner between two monitors doesn't
    // count).
    CornerEvent Update(float fromRight, float y, float height, bool outer);
    // The bar was opened or closed some other way. Back to idle; the corner counts again only after the cursor
    // has left it, so a cursor resting there doesn't reopen what was just closed.
    void Reset();
    bool Active() const;   // the hint or a mouse-opened bar is up

private:
    enum class State { Idle, Hint, Open };
    CornerParams p_;
    State state_ = State::Idle;
    bool armed_ = true;
    float startY_ = 0;
};
