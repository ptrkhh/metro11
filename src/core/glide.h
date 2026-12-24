#pragma once

// A list that runs on after the finger let go of it, slowing down. Distances are DIPs.

// Where the list is `ms` after it was let go at `from` with `velocity` (per second), within 0 and `end`.
float GlideAt(float from, float velocity, float ms, float end);
bool GlideOver(float velocity, float ms);   // slower than 5 DIP per second
