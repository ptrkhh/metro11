#pragma once
#include <windows.h>
#include "swipe.h"

// Units are physical pixels unless a name ends in Dip.
// Strip for one edge of a monitor; width = max(1, lround(widthDip * dpi / 96)).
// The top strip spans between the two side strips.
RECT StripRect(Edge e, const RECT& monitor, UINT dpi, float widthDip);
// Inward distance of p from the edge, in DIPs: float(pixel distance) * 96.0f / float(dpi).
float InwardDip(Edge e, const RECT& monitor, UINT dpi, POINT p);
// True once the cursor is more than marginDip from the strip: Chebyshev distance
// to the strip's nearest pixel (0 inside), converted to DIPs like InwardDip.
bool StripShouldReturn(const RECT& strip, UINT dpi, float marginDip, POINT cursor);
