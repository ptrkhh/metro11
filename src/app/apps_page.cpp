#include "apps_page.h"
#include <windows.h>
#include <utility>
#include "apps_view.h"
#include "motion.h"
#include "page_swipe.h"
#include "start.h"
#include "start_view.h"
#include "turn.h"

namespace {
constexpr double kStepMs = 2;   // a step begins no row after this long: most take under 1 ms, a few 3
constexpr float kNear = 8;      // DIP: this near its place, the page takes taps. Its last 8 DIP take it a third of its time [C]

bool g_onApps = false;
bool g_swiping = false;         // a finger has the page
float g_from = 0;               // where it was as the swipe began
UINT_PTR g_timer = 0;           // for the next step

Turn& Way() {   // how far up the pages are: 0 shows Start's own, 1 All Apps
    static Turn turn;
    return turn;
}

void CALLBACK OnStep(HWND, UINT, UINT_PTR, DWORD) {
    // Under a finger only what it would find missing: now and then Windows takes 10 ms for a drawing, to make room.
    if (!StartOpen() || !BuildApps(kStepMs, StartPressed())) KillTimer(nullptr, std::exchange(g_timer, 0));
}
}   // namespace

bool OnAppsPage() { return g_onApps; }
bool PageMoving() { return g_swiping || Way().Left() * StartMon().h > kNear; }

void TurnPage(bool toApps) {
    if (toApps == g_onApps && !g_swiping) return;
    g_onApps = toApps;
    g_swiping = false;
    Way().To(toApps, motion::kPageMs);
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
    g_onApps = g_swiping = false;
    AppsScroller().ScrollHome();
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
