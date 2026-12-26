#pragma once
#include <windows.h>
#include <d2d1_1.h>
#include <string>
#include <vector>
#include "apps.h"
#include "scroller.h"
#include "ui.h"

// What All Apps shows (spec 9.5), but for its title and buttons (start_view.cpp). UI thread only. DIPs are Start's, from the
// monitor's top-left.
struct AppRow {
    std::wstring app;               // the Apps folder ID
    D2D1_RECT_F rect;               // the whole row, with the page scrolled to the start
    D2D1_RECT_F plate;              // the icon's square: the flip starts from it
    ui::wuc::SpriteVisual visual{nullptr};   // the whole row, drawn as one picture; null until its turn in BuildApps
};
const std::vector<AppRow>& AppRowViews();
int AppRowAt(D2D1_POINT_2F p);      // as it is scrolled; -1: none
struct AppLetter {                  // a square of the letters, one for each heading in their order (apps_page.h has when they show)
    D2D1_RECT_F rect;               // it doesn't scroll
    float scroll;                   // how far the page is scrolled with the heading at its left margin
    ui::wuc::SpriteVisual visual{nullptr};   // null until its turn in BuildApps
};
const std::vector<AppLetter>& AppLetters();
int LetterAt(D2D1_POINT_2F p);      // -1: none
Scroller& AppsScroller();
ui::wuc::ContainerVisual AppsVisual();   // all of it
ui::wuc::ContainerVisual AppRowsVisual();   // the rows and headings in it; it scrolls
// The plate of `app`'s row on its own, for OpenSplash: drawn so large that it is sharp until it has turned.
ui::wuc::SpriteVisual AppPlate(const App& app, float scale = 0);   // scale 0: StartMon()'s

// Sorts the apps and gives the rows their places for StartMon(). A row that was there goes to its new place at once and
// keeps its picture until BuildApps has the new one. So does a letter. Their numbers change here and nowhere else.
void PlanApps();
// Draws rows and letters for about `ms`, what the screen shows first; or `missingOnly` what is missing there. False: all are done.
bool BuildApps(double ms, bool missingOnly);
bool AppsMissing();                 // whether something is missing on the screen
