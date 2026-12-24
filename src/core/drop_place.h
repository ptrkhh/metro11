#pragma once

// Where a window that is dragged by touch goes when it is let go: onto a half of the screen, onto all of it, or
// nowhere. Distances are DIPs.
enum class DropPlace { Cancel, Left, Right, Full };

// x: the pointer, from the monitor's left. strip: the width of the strip while it shows, else 0. sides: the window
// can be snapped.
DropPlace PlaceAt(float x, float width, float strip, bool sides);
