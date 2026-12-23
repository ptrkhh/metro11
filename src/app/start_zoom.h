#pragma once
#include "ui.h"

// Start's zoomed-out view (spec 9.5, Pinch): all groups at once, small, with their names above them. UI thread only.
// start.cpp has the pointers, the wheel and the keys; positions are Start DIPs.
bool ZoomedOut();             // the view Start shows or is on its way to; during a pinch, the one it began in
bool ZoomMoving();            // it is still on its way: what a pointer meets isn't where it will be
void ZoomStartOut();          // from wherever the picture is, also in mid-pinch; so does the next one
void ZoomStartIn(int group);  // to that group, an index in GroupViews(); -1: to where Start was scrolled before
int GroupAt(D2D1_POINT_2F p); // the index in GroupViews() of the group there in the zoomed-out view, its name's line included; -1: none

// Two fingers: the picture follows them. A spread goes to the group between the two.
void BeginPinch(D2D1_POINT_2F a, D2D1_POINT_2F b);
void PinchTo(D2D1_POINT_2F a, D2D1_POINT_2F b);
void EndPinch();              // on to the view it is nearer to

// For start.cpp's opening: the normal view, at once.
void ResetZoom();
// For a build, with its GroupViews() made: scales `picture`, which holds TilesVisual(), and draws the names. The view stays.
void BuildZoom(const ui::wuc::ContainerVisual& picture);
void ShowInNormalView(const ui::wuc::Visual& v);   // its opacity: gone in the zoomed-out one
