#include "hot_corner.h"
#include <cmath>

HotCorner::HotCorner(CornerParams p) : p_(p) {}

CornerEvent HotCorner::Update(float fromEdge, float y, float height, bool counts, bool onHint, bool held) {
    const bool inCorner = counts && fromEdge <= 0.0f &&
                          ((p_.top && y < p_.cornerDip) || (p_.bottom && y > height - p_.cornerDip));
    switch (state_) {
    case State::Idle:
        if (!inCorner) armed_ = true;
        if (!inCorner || !armed_) return CornerEvent::None;
        state_ = State::Hint;
        startY_ = y;
        return CornerEvent::Hint;
    case State::Hint:
        if (fromEdge > p_.barDip) break;
        if (held && !onHint) {
            Reset();
            return CornerEvent::Hide;
        }
        if (!held && (onHint || (fromEdge <= p_.edgeDip && std::abs(y - startY_) >= p_.slideDip))) {
            state_ = State::Open;
            return CornerEvent::Open;
        }
        return CornerEvent::None;
    case State::Open:
        if (fromEdge > p_.barDip) break;
        return CornerEvent::None;
    }
    state_ = State::Idle;   // the cursor left the bar's column
    armed_ = true;
    return CornerEvent::Hide;
}

void HotCorner::Reset() {
    state_ = State::Idle;
    armed_ = false;
}

bool HotCorner::Active() const { return state_ != State::Idle; }
