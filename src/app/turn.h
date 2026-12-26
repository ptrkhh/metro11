#pragma once
#include <windows.h>
#include <chrono>
#include "ui.h"

float MainCurveAt(float t);   // how far the main curve is at the time t, both 0 to 1: the compositor doesn't tell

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
    float Left() const;              // how far from that end it still is, while no fingers have it
    void Follow(float share);        // the fingers are there now
    // Stops a run where it is, for Follow to go on from. Share() then tells where that is, to within a frame or two of the
    // run: the compositor knows it exactly, so nothing jumps.
    void Hold();
    void To(bool out, int ms);       // to 1 or 0 on the main curve, from wherever it is. There already: nothing
    void Reset();                    // 0, at once

private:
    struct Rest {                    // one of the last runs, as far as the UI thread can tell
        float from = 0;
        int ms = 0;
        std::chrono::steady_clock::time_point start;
        float Left() const;
    };
    ui::wuc::CompositionPropertySet motion_{nullptr};
    Rest rests_[4];
    size_t next_ = 0;
    float share_ = 0;
    bool stopped_ = false;           // Hold stopped the runs; To lets them go on
    float held_ = 0;                 // what they had left then
    ULONGLONG endMs_ = 0;            // when the last run to an end is over
};
