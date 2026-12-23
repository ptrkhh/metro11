#pragma once
#include "ui.h"

// All Apps' life (spec 9.5): the way between it and Start's own page, which it lies below, and its building. UI thread only.
// start.cpp has the pointers and the keys.
bool OnAppsPage();                  // the page Start shows or is on its way to; during a swipe, the one it began on
bool PageMoving();                  // a finger has it, or it is still visibly on its way: what a pointer meets isn't in its place
void TurnPage(bool toApps);         // from wherever it is
void BeginSwipe();                  // a finger has the page: it stays where it is, also in the middle of its way
void SwipeTo(float upDip);          // since BeginSwipe
void EndSwipe(float upVelocity);    // DIP/s
void ResetPage();                   // Start's own page, at once: for an opening

// The letters: a square for each heading in place of the rows (apps_view.h, AppLetters). They go as the page turns to Start.
bool LettersShown();                // All Apps shows them or is on its way to them: so only while it is OnAppsPage()
bool LettersMoving();               // still visibly on the way there or back, as in PageMoving
void ShowLetters(bool show, int letter = -1);   // away: to the heading of that one, an index in AppLetters(); -1: where the page was
// Two fingers: they turn the view once they are near enough or far enough apart, and again if they go back. It doesn't follow them.
void BeginLettersPinch(D2D1_POINT_2F a, D2D1_POINT_2F b);
void LettersPinchTo(D2D1_POINT_2F a, D2D1_POINT_2F b);
// Its Opacity: `v` goes as the letters come, or with `letters` as they go; and its Scale around its CenterPoint, `away` once it is gone.
void GoWithLetters(const ui::wuc::Visual& v, bool letters, float away = 1);

// After an opening, and when what All Apps shows has changed: PlanApps at once, then the rows and letters in steps while Start is
// open, what the screen shows first. Most steps take 2-3 ms, but one in which Windows makes room for a picture takes 10-25 ms: so
// while a pointer is down only those come that are missing on the screen. Not while a row or a letter is pressed.
void PrepareAppsPage();
void CarryOnPage(const ui::wuc::Visual& v, bool apps);   // its Offset.Y: `v` is part of Start's page, or of All Apps
