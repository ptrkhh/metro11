#include "apps_page.h"
#include <windows.h>
#include <string>
#include <utility>
#include "apps_view.h"
#include "motion.h"
#include "page_swipe.h"
#include "start.h"
#include "start_view.h"
#include "start_zoom.h"
#include "turn.h"

namespace {
constexpr double kStepMs = 2;   // a step begins no row after this long: most take under 1 ms, a few 3
constexpr double kMissingMs = 5;   // the same for what is missing on the screen, while no pointer is down
constexpr float kNear = 8;      // DIP: this near its place, the page takes taps. Its last 8 DIP take it a third of its time [C]
constexpr float kNearShare = 0.01f;   // the same for the letters and back: the last 100 of 300 ms. A double tap's second one comes before
constexpr float kPinch = 0.8f, kSpread = 1.25f;   // the fingers' distance over the first one, from where on the view turns

bool g_onApps = false;
bool g_swiping = false;         // a finger has the page
float g_from = 0;               // where it was as the swipe began
UINT_PTR g_timer = 0;           // for the next step
bool g_letters = false;
float g_span = 1;               // the fingers' distance as the pinch began

Turn& Way() {   // how far up the pages are: 0 shows Start's own, 1 All Apps
    static Turn turn;
    return turn;
}

Turn& Zoom() {   // 0 shows the rows, 1 the letters
    static Turn turn;
    return turn;
}

void CALLBACK OnStep(HWND, UINT, UINT_PTR, DWORD) {
    // Under a finger only what it would find missing: now and then Windows takes 10 ms for a drawing, to make room.
    const bool pressed = StartPressed(), missing = !pressed && AppsMissing();
    if (!StartOpen() || !BuildApps(missing ? kMissingMs : kStepMs, pressed || missing)) KillTimer(nullptr, std::exchange(g_timer, 0));
}
}   // namespace

bool OnAppsPage() { return g_onApps; }
bool PageMoving() { return g_swiping || Way().Left() * StartMon().h > kNear; }

void TurnPage(bool toApps) {
    if (toApps == g_onApps && !g_swiping) return;
    g_onApps = toApps;
    g_swiping = false;
    Way().To(toApps, motion::kPageMs);
    if (!toApps) ShowLetters(false);   // both at once, as Start's own page: it comes back with its rows
}

void BeginSwipe() {
    Way().Hold();
    g_from = Way().Share();
    g_swiping = true;
}

void SwipeTo(float upDip) {
    if (g_swiping) Way().Follow(SwipeShare(g_from, upDip, StartMon().h));
}

void EndSwipe(float upVelocity) {
    if (g_swiping) TurnPage(SwipeEndsOnApps(Way().Share(), upVelocity));
}

void ResetPage() {
    Way().Reset();
    Zoom().Reset();
    g_onApps = g_swiping = g_letters = false;
    AppsScroller().ScrollHome();
}

bool LettersShown() { return g_letters; }
bool LettersMoving() { return Zoom().Left() > kNearShare; }

void ShowLetters(bool show, int letter) {
    if (show) AppsScroller().ScrollStep(0);   // the wheel's scroll can still coast
    else if (letter >= 0) AppsScroller().ScrollTo(AppLetters()[size_t(letter)].scroll);   // the rows don't show yet; it stops at the end
    g_letters = show;
    Zoom().To(show, motion::kZoomMs);
}

void BeginLettersPinch(D2D1_POINT_2F a, D2D1_POINT_2F b) { g_span = Span(a, b); }

void LettersPinchTo(D2D1_POINT_2F a, D2D1_POINT_2F b) {
    const float ratio = Span(a, b) / g_span;
    if (g_letters ? ratio > kSpread : ratio < kPinch) ShowLetters(!g_letters);
}

void GoWithLetters(const ui::wuc::Visual& v, bool letters, float away) {   // exactly 1 at rest, so the text is sharp
    const std::wstring gone = letters ? L"(1 - m.Out)" : L"m.Out", size = L"1 + more * " + gone;
    const auto run = [&](const wchar_t* channel, const std::wstring& expression) {
        const auto a = ui::Compositor().CreateExpressionAnimation(expression);
        a.SetReferenceParameter(L"m", Zoom().Properties());
        if (away != 1) a.SetScalarParameter(L"more", away - 1);
        v.StartAnimation(channel, a);
    };
    run(L"Opacity", L"1 - " + gone);
    if (away != 1) run(L"Scale", L"Vector3(" + size + L", " + size + L", 1)");   // else it is another's: a button's press
}

void PrepareAppsPage() {
    PlanApps();
    if (!g_timer) g_timer = SetTimer(nullptr, 0, USER_TIMER_MINIMUM, OnStep);
}

void CarryOnPage(const ui::wuc::Visual& v, bool apps) {   // whole pixels, so the text is sharp on the way too
    const ui::Monitor& mon = StartMon();
    const auto y = ui::Compositor().CreateExpressionAnimation(apps ? L"(h - Round(m.Out * h)) / scale" : L"-Round(m.Out * h) / scale");
    y.SetReferenceParameter(L"m", Way().Properties());
    y.SetScalarParameter(L"h", float(mon.px.bottom - mon.px.top));
    y.SetScalarParameter(L"scale", mon.scale);
    v.StartAnimation(L"Offset.Y", y);
}
