#pragma once
#include <windows.h>
#include "ui.h"

// From one view to another: a number from 0 (the first) to 1 (the other) that follows the fingers or runs to an end, worked
// out by the compositor in every frame. An expression reads it as the scalar kProperty of Properties(): "m.Out", say, with
// those as its reference "m". UI thread only, after ui::Init.
class Turn {
public:
    static constexpr wchar_t kProperty[] = L"Out";
    Turn();
    const ui::wuc::CompositionPropertySet& Properties() const { return motion_; }
    float Share() const { return share_; }   // where the fingers are, or the end it runs to
    bool Moving() const { return GetTickCount64() < endMs_; }   // still on its way to an end
    void Follow(float share);        // the fingers are there now
    void To(bool out, int ms);       // to 1 or 0 on the main curve, from wherever it is
    void Reset();                    // 0, at once

private:
    ui::wuc::CompositionPropertySet motion_{nullptr};
    size_t next_ = 0;
    float share_ = 0;
    ULONGLONG endMs_ = 0;            // when the last run to an end is over
};
