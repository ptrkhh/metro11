#pragma once
#include <windows.h>
#include "edge_swipe.h"

// Strip widths the user picked on the device (edge-spike findings): the right strip is thinner, so more of a
// scrollbar at the right edge stays draggable by touch.
inline constexpr float kLeftStripDip = 8.0f, kRightStripDip = 6.0f;

// Units are physical pixels unless a name ends in Dip.
// The strip along one edge of a monitor; width = max(1, lround(widthDip * dpi / 96)).
RECT StripRect(Edge e, const RECT& monitor, UINT dpi, float widthDip);
// Inward distance of p from the edge, in DIPs: float(pixel distance) * 96.0f / float(dpi).
float InwardDip(Edge e, const RECT& monitor, UINT dpi, POINT p);
// True once the cursor is more than marginDip from the strip: Chebyshev distance to the strip's nearest pixel
// (0 inside), converted to DIPs like InwardDip.
bool StripShouldReturn(const RECT& strip, UINT dpi, float marginDip, POINT cursor);
