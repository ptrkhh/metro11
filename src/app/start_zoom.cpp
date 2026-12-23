#include "start_zoom.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <string>
#include <vector>
#include "look.h"
#include "motion.h"
#include "start_grid.h"
#include "start_view.h"
#include "zoom_layout.h"

namespace {
namespace wuc = winrt::Windows::UI::Composition;

constexpr float kLeastSpan = 40;   // DIP: two fingers nearer than this count as this far apart [C]

// How far out the picture is, worked out by the compositor in every frame: Out, 0 (normal) to 1, is Share plus what is
// left of the last turns. Share is where the fingers are, or the view it goes to. A turn moves Share there at once and
// adds the difference, which then runs out on the main curve. So nothing jumps, whatever is still running.
wuc::CompositionPropertySet g_motion{nullptr};
constexpr const wchar_t* kTurns[] = {L"A", L"B", L"C", L"D"};
size_t g_turn = 0;                 // ponytail: a fifth turn within 300 ms cuts the first one's last bit off
float g_share = 0;
bool g_zoomed = false;
ULONGLONG g_turnedMs = 0;          // when the last turn began
ZoomView g_view;                   // the zoomed-out view
std::optional<float> g_before;     // where Start was scrolled, once a spread has scrolled it to a group
float g_span = kLeastSpan;         // the fingers' distance as the pinch began

const wuc::CompositionPropertySet& Motion() {
    if (g_motion) return g_motion;
    const wuc::Compositor c = ui::Compositor();
    g_motion = c.CreatePropertySet();
    for (const wchar_t* s : {L"Share", L"A", L"B", L"C", L"D", L"Out"}) g_motion.InsertScalar(s, 0);
    const auto out = c.CreateExpressionAnimation(L"Clamp(m.Share + m.A + m.B + m.C + m.D, 0, 1)");
    out.SetReferenceParameter(L"m", g_motion);
    g_motion.StartAnimation(L"Out", out);
    return g_motion;
}

wuc::ExpressionAnimation WithMotion(const wchar_t* expression) {
    const auto a = ui::Compositor().CreateExpressionAnimation(expression);
    a.SetReferenceParameter(L"m", Motion());
    return a;
}

void SetShare(float share) {
    g_share = share;
    Motion().InsertScalar(L"Share", share);
}

void Turn(bool out) {
    const float rest = g_share - (out ? 1.0f : 0.0f);
    const wchar_t* turn = kTurns[g_turn++ % std::size(kTurns)];
    Motion().StopAnimation(turn);
    Motion().InsertScalar(turn, rest);   // for a frame drawn before the animation starts
    ui::Animate(Motion(), turn, rest, 0, 0, motion::kZoomMs);
    SetShare(out ? 1.0f : 0.0f);
    g_zoomed = out;
    g_turnedMs = GetTickCount64();
    if (!out) g_before.reset();
}

// Where the way in leads. All the way out the scroll doesn't show, so it is there at once; else it slides along.
void ScrollIn(float to) {
    if (g_share == 1 && !ZoomMoving()) ScrollTo(to);
    else ScrollGlide(to);
}

float PlaceOf(int group) {   // scrolled to the group: its left edge at the page margin
    return std::clamp(GroupViews()[size_t(group)].rect.left - look::kStartLeft, 0.0f, ScrollEnd());
}

float Span(D2D1_POINT_2F a, D2D1_POINT_2F b) { return std::max(kLeastSpan, std::hypot(a.x - b.x, a.y - b.y)); }
}   // namespace

bool ZoomedOut() { return g_zoomed; }
bool ZoomMoving() { return GetTickCount64() - g_turnedMs < motion::kZoomMs; }

void ZoomStartOut() {
    ScrollStep(0);   // the wheel's scroll can still coast
    Turn(true);
}

void ZoomStartIn(int group) {
    if (group >= 0) ScrollIn(PlaceOf(group));
    else if (g_before) ScrollIn(std::min(*g_before, ScrollEnd()));
    Turn(false);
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
    SetShare(g_zoomed ? 1 - PinchIn(ratio) : PinchOut(ratio));
}

void EndPinch() { Turn(g_share > 0.5f); }

void ResetZoom() {
    for (const wchar_t* turn : kTurns) {
        Motion().StopAnimation(turn);
        Motion().InsertScalar(turn, 0);
    }
    SetShare(0);
    g_zoomed = false;
    g_turnedMs = 0;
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
