#pragma once

// The charms bar's three charms (Search, Start, Settings), centred on the bar's height with Start in the middle.
inline constexpr int kCharmCount = 3;
float CharmCenterY(int index, float barHeight, float pitch);   // DIPs from the bar's top
int CharmAt(float y, float barHeight, float pitch);           // the charm at y, or -1
