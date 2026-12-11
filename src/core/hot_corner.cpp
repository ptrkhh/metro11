#include "hot_corner.h"
#include <cmath>

HotCorner::HotCorner(CornerParams p) : p_(p) {}

CornerEvent HotCorner::Update(float fromRight, float y, float height, bool outer) {
    const bool inCorner = outer && fromRight <= 0.0f && (y < p_.cornerDip || y > height - p_.cornerDip);
    switch (state_) {
    case State::Idle:
        if (!inCorner) armed_ = true;
        if (!inCorner || !armed_) return CornerEvent::None;
        state_ = State::Hint;
        startY_ = y;
        return CornerEvent::Hint;
    case State::Hint:
        if (fromRight > p_.barDip) break;
        if (fromRight <= p_.edgeDip && std::abs(y - startY_) >= p_.slideDip) {
            state_ = State::Open;
            return CornerEvent::Open;
        }
        return CornerEvent::None;
    case State::Open:
        if (fromRight > p_.barDip) break;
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
