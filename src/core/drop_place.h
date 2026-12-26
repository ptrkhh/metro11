#pragma once

// Where a window that is dragged by touch goes when it is let go: onto a half of the screen, onto all of it, or
// nowhere. Distances are DIPs.
enum class DropPlace { Cancel, Left, Right, Top, Bottom, Full };

// x, y: the pointer, from the monitor's top left. A monitor that is higher than wide has Top and Bottom, any other Left and
// Right. strip: the width of the strip while it shows, else 0. sides: the window can be snapped.
DropPlace PlaceAt(float x, float y, float width, float height, float strip, bool sides);
