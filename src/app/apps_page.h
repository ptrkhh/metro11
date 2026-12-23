#pragma once
#include "ui.h"

// All Apps' life (spec 9.5): the way between it and Start's own page, which it lies below, and its building. UI thread only.
// start.cpp has the pointers and the keys.
bool OnAppsPage();                  // the page Start shows or is on its way to; during a swipe, the one it began on
bool PageMoving();                  // it is still on its way, or under a finger: what a pointer meets isn't where it will be
void TurnPage(bool toApps);         // from wherever it is
void BeginSwipe();                  // a finger has the page: it stays where it is, also in the middle of its way
void SwipeTo(float upDip);          // since BeginSwipe
void EndSwipe(float upVelocity);    // DIP/s
void ResetPage();                   // Start's own page, at once: for an opening
// After an opening, and when what All Apps shows has changed: PlanApps at once, then the rows in steps of at most 8 ms, column
// by column, while Start is open. While a pointer is down only rows that are missing on the screen come. Not while a row is
// pressed.
void PrepareAppsPage();
void CarryOnPage(const ui::wuc::Visual& v, bool apps);   // its Offset.Y: `v` is part of Start's page, or of All Apps
