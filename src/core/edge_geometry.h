#pragma once
#include <windows.h>
#include "edge_swipe.h"

// The side strips' width, unless the user picks another one: 4 DIP (Plan 3, narrowed from 6 so more of a classic scrollbar at
// the right edge stays reachable by touch). Windows 11's thin scrollbars that hug the edge stay under the strip at any width
// that still catches swipes: drag those by touchpad, mouse or pen, or pan the content.
inline constexpr float kSideStripDip = 4.0f;
// So far along the edge from a corner counts as in it, for the mouse. The user found Windows' own 6 px too small.
inline constexpr float kCornerDip = 24.0f;
// At the top: as wide as the zone in which a swipe from there may begin, or the app would get the touch as well.
inline constexpr float kTopStripDip = 12.0f;

// Units are physical pixels unless a name ends in Dip.
// The strip along one edge of a monitor; width = max(1, lround(widthDip * dpi / 96)).
RECT StripRect(Edge e, const RECT& monitor, UINT dpi, float widthDip);
// Inward distance of p from the edge, in DIPs: float(pixel distance) * 96.0f / float(dpi).
float InwardDip(Edge e, const RECT& monitor, UINT dpi, POINT p);
// True once the cursor is more than marginDip from the strip: Chebyshev distance to the strip's nearest pixel
// (0 inside), converted to DIPs like InwardDip.
bool StripShouldReturn(const RECT& strip, UINT dpi, float marginDip, POINT cursor);
// The pixel of `monitor` under a contact. x and y go from 0 to 1 across the touchscreen as it is built in, from its own top
// left; `orientation` is the display's (DMDO_DEFAULT, _90, _180, _270). With DMDO_90 the device is turned clockwise: what was
// its left edge is at the top.
POINT OnMonitor(float x, float y, DWORD orientation, const RECT& monitor);
// The cursor is about to go from `monitor` to `to`, on another one. True if it would leave within `px` of a corner, along the
// edge that it crosses: then `to` becomes the place on that edge, where it is to stop.
bool StopsInCorner(const RECT& monitor, LONG px, POINT& to);
// Sliding from a corner that opens something along its side edge, with another monitor beyond: a finger doesn't go straight, so the
// edge holds the cursor. Not once it has gone further in than `columnPx`, or has pushed across by `pushPx` more than it went along.
class EdgeSlide {
public:
    // Fed with every move, from `from` on `monitor` to `to`. True if the edge holds it: then `to` becomes the place on the edge.
    bool Holds(const RECT& monitor, LONG cornerPx, LONG columnPx, LONG pushPx, POINT from, POINT& to);

private:
    enum class Side { None, Left, Right } side_ = Side::None;
    LONG push_ = 0;
};
// Where a panel of Windows' that lies at `r` on `from` belongs on `to`: at the same side, or as far in the middle. It keeps its
// size, as its content does, unless it fills `from` from side to side, or nearly: then it fills `to`, with the same margins.
RECT OnOtherMonitor(const RECT& r, const RECT& from, const RECT& to);
