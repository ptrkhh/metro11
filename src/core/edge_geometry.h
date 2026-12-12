#pragma once
#include <windows.h>
#include "edge_swipe.h"

// Strip widths the user picked on the device: left 8 DIP (Plan 1); right 4 DIP (Plan 3, narrowed from 6 so more of a
// classic scrollbar at the right edge stays reachable by touch). Windows 11's thin scrollbars that hug the edge stay
// under the strip at any width that still catches swipes: drag those by touchpad, mouse or pen, or pan the content.
inline constexpr float kLeftStripDip = 8.0f, kRightStripDip = 4.0f;

// Units are physical pixels unless a name ends in Dip.
// The strip along one edge of a monitor; width = max(1, lround(widthDip * dpi / 96)).
RECT StripRect(Edge e, const RECT& monitor, UINT dpi, float widthDip);
// Inward distance of p from the edge, in DIPs: float(pixel distance) * 96.0f / float(dpi).
float InwardDip(Edge e, const RECT& monitor, UINT dpi, POINT p);
// True once the cursor is more than marginDip from the strip: Chebyshev distance to the strip's nearest pixel
// (0 inside), converted to DIPs like InwardDip.
bool StripShouldReturn(const RECT& strip, UINT dpi, float marginDip, POINT cursor);
