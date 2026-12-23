#include "start_corner.h"

TipEvent StartCorner::Update(bool inCorner, bool onTip) {
    if (!showing_) {
        if (!inCorner) {
            armed_ = true;
            return TipEvent::None;
        }
        if (!armed_) return TipEvent::None;
        showing_ = true;
        return TipEvent::Show;
    }
    if (onTip || inCorner) return TipEvent::None;
    showing_ = false;
    return TipEvent::Hide;
}

void StartCorner::Reset() {
    showing_ = false;
    armed_ = false;
}
