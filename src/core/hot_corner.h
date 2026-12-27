#pragma once

// The corners of one edge for the mouse, touchpad and pen (spec 9.3), as in Windows 8.1: reaching one shows a hint; sliding
// from there along the edge, or pointing at what the hint shows, opens the bar; leaving the bar's column hides either. The
// right edge has the charms, the left one, with only its top corner, the switcher. Distances are DIPs. Fed with cursor
// samples about every 50 ms.
enum class CornerEvent { None, Hint, Open, Hide };

struct CornerParams {
    float cornerDip = 8;   // this close to the top or bottom is the corner
    float slideDip = 24;   // travel along the edge, from where the hint showed, that opens the bar
    float edgeDip = 8;     // ... counted while the cursor is this close to the edge
    float barDip = 86;     // further than this from the edge, the hint or the bar goes
    bool top = true, bottom = true;   // which of the edge's two corners there are
};

class HotCorner {
public:
    explicit HotCorner(CornerParams p = {});
    // fromEdge: distance from the edge's outermost pixel column in DIPs, exactly 0 on it (only that column is the
    // corner). y: from the monitor's top. outer: nothing lies beyond the edge (a corner between two monitors doesn't
    // count). onHint: the cursor is on what the hint shows. held: a mouse button is down; beside what the hint shows that is a
    // drag in the app, so the hint goes.
    CornerEvent Update(float fromEdge, float y, float height, bool outer, bool onHint = false, bool held = false);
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
