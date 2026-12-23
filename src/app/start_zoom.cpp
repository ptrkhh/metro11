#include "start_zoom.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>
#include "look.h"
#include "motion.h"
#include "start_grid.h"
#include "start_view.h"
#include "turn.h"
#include "zoom_layout.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr float kLeastSpan = 40;   // DIP: two fingers nearer than this count as this far apart [C]

bool g_zoomed = false;
ZoomView g_view;                   // the zoomed-out view
std::optional<float> g_before;     // where Start was scrolled, once a spread has scrolled it to a group
float g_span = kLeastSpan;         // the fingers' distance as the pinch began

Turn& Motion() {   // how far out the picture is: 0 is the normal view, 1 the zoomed-out one
    static Turn turn;
    return turn;
}

wuc::ExpressionAnimation WithMotion(const wchar_t* expression) {
    const auto a = ui::Compositor().CreateExpressionAnimation(expression);
    a.SetReferenceParameter(L"m", Motion().Properties());
    return a;
}

void TurnTo(bool out) {
    Motion().To(out, motion::kZoomMs);
    g_zoomed = out;
    if (!out) g_before.reset();
}

// Where the way in leads. All the way out the scroll doesn't show, so it is there at once; else it slides along.
void ScrollIn(float to) {
    if (Motion().Share() == 1 && !ZoomMoving()) ScrollTo(to);
    else ScrollGlide(to);
}

float PlaceOf(int group) {   // scrolled to the group: its left edge at the page margin
    return std::clamp(GroupViews()[size_t(group)].rect.left - look::kStartLeft, 0.0f, ScrollEnd());
}

float Span(D2D1_POINT_2F a, D2D1_POINT_2F b) { return std::max(kLeastSpan, std::hypot(a.x - b.x, a.y - b.y)); }
}   // namespace

bool ZoomedOut() { return g_zoomed; }
bool ZoomMoving() { return Motion().Moving(); }

void ZoomStartOut() {
    ScrollStep(0);   // the wheel's scroll can still coast
    TurnTo(true);
}

void ZoomStartIn(int group) {
    if (group >= 0) ScrollIn(PlaceOf(group));
    else if (g_before) ScrollIn(std::min(*g_before, ScrollEnd()));
    TurnTo(false);
}

int GroupAt(D2D1_POINT_2F p) {
    for (int i = 0; i < int(GroupViews().size()); ++i) {
        const D2D1_RECT_F r = GroupOnScreen(i);
        if (p.x >= r.left && p.x < r.right && p.y >= r.top - look::kGroupNameAbove && p.y < (g_zoomed ? r.bottom : r.top)) return i;
    }
    return -1;
}

D2D1_RECT_F GroupOnScreen(int group) {
    const D2D1_RECT_F& r = GroupViews()[size_t(group)].rect;
    if (!g_zoomed) return {r.left - ScrollPosition(), r.top, r.right - ScrollPosition(), r.bottom};
    const float left = g_view.left + (r.left - look::kStartLeft) * g_view.scale;
    return {left, g_view.top, left + (r.right - r.left) * g_view.scale, g_view.top + (r.bottom - r.top) * g_view.scale};
}

D2D1_POINT_2F FromZoomedOut(D2D1_POINT_2F p) {
    return {look::kStartLeft + (p.x - g_view.left) / g_view.scale, GroupViews()[0].rect.top + (p.y - g_view.top) / g_view.scale};
}

void BeginPinch(D2D1_POINT_2F a, D2D1_POINT_2F b) {
    g_span = Span(a, b);
    if (!g_zoomed) return;
    if (!g_before) g_before = ScrollPosition();
    const int group = GroupAt({(a.x + b.x) / 2, (a.y + b.y) / 2});
    ScrollIn(group >= 0 ? PlaceOf(group) : std::min(*g_before, ScrollEnd()));
}

void PinchTo(D2D1_POINT_2F a, D2D1_POINT_2F b) {
    const float ratio = Span(a, b) / g_span;
    Motion().Follow(g_zoomed ? 1 - PinchIn(ratio) : PinchOut(ratio));
}

void EndPinch() { TurnTo(Motion().Share() > 0.5f); }

void ResetZoom() {
    Motion().Reset();
    g_zoomed = false;
    g_before.reset();
}

void BuildZoom(const wuc::ContainerVisual& picture) {
    const std::vector<GroupView>& groups = GroupViews();
    const ui::Monitor& mon = StartMon();
    const float top = groups.empty() ? 0 : groups.front().rect.top;
    g_view = groups.empty() ? ZoomOut(0, 0, mon.w, mon.h)
                            : ZoomOut(groups.back().rect.right - look::kStartLeft, groups.front().rect.bottom - top, mon.w, mon.h);
    // Between the normal view, scrolled as the tracker says in that very frame, and the zoomed-out one. All the way out
    // the scroll cancels out; all the way in this is exactly nothing, so the text stays sharp.
    const auto offset = WithMotion(L"Vector3(m.Out * (left - scale * (start + tiles.Offset.X)), m.Out * y, 0)");
    offset.SetReferenceParameter(L"tiles", TilesVisual());
    offset.SetScalarParameter(L"left", g_view.left);
    offset.SetScalarParameter(L"scale", g_view.scale);
    offset.SetScalarParameter(L"start", look::kStartLeft);
    offset.SetScalarParameter(L"y", g_view.top - g_view.scale * top);
    picture.StartAnimation(L"Offset", offset);
    const auto scale = WithMotion(L"Vector3(1 + m.Out * (scale - 1), 1 + m.Out * (scale - 1), 1)");
    scale.SetScalarParameter(L"scale", g_view.scale);
    picture.StartAnimation(L"Scale", scale);

    for (const GroupView& g : groups) {   // the names go with their groups, but keep their size
        const std::wstring& name = Layout().groups[g.group].name;
        if (name.empty()) continue;
        const wuc::SpriteVisual v = NameSprite(name, (g.rect.right - g.rect.left + kGroupGap) * g_view.scale - look::kZoomNameGap);
        const float x = g_view.left + (g.visual.Offset().x - look::kStartLeft) * g_view.scale;   // the group's, zoomed out
        const auto place = ui::Compositor().CreateExpressionAnimation(L"Vector3(x / picture.Scale.X, y / picture.Scale.X, 0)");
        place.SetReferenceParameter(L"picture", picture);
        place.SetScalarParameter(L"x", ui::Snap(x, mon.scale) - x);   // whole pixels there
        place.SetScalarParameter(L"y", ui::Snap(g_view.top - look::kGroupNameAbove, mon.scale) - g_view.top);
        v.StartAnimation(L"Offset", place);
        const auto size = ui::Compositor().CreateExpressionAnimation(L"Vector3(1 / picture.Scale.X, 1 / picture.Scale.X, 1)");
        size.SetReferenceParameter(L"picture", picture);
        v.StartAnimation(L"Scale", size);
        v.StartAnimation(L"Opacity", WithMotion(L"Clamp(2 * m.Out - 1, 0, 1)"));   // once the small one has gone
        g.visual.Children().InsertAtTop(v);
    }
}

void ShowInNormalView(const wuc::Visual& v) { v.StartAnimation(L"Opacity", WithMotion(L"Clamp(1 - 2 * m.Out, 0, 1)")); }
