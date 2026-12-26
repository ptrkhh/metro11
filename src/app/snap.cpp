#include "snap.h"
#include <string>
#include <utility>
#include <vector>
#include "actions.h"
#include "app.h"
#include "files.h"
#include "maximizer.h"
#include "windows.h"

namespace {
constexpr UINT kTickMs = 15;
// In front and maximized; the user holds no key that would change ours; for the bottom, the first keys have snapped it at the top;
// snapped.
enum class Step { Front, Keys, Top, Snapped };
constexpr ULONGLONG kLimitMs[] = {500, 1000, 1250, 1500};   // each is over so long after the beginning at the latest
constexpr LONG kClearPx = 16;   // a window at the top or the bottom ends at least so far from the other edge, however high it has to be

struct Snap {
    HWND window = nullptr;   // null: none is under way
    DropPlace half = DropPlace::Left;
    std::function<void(bool)> done;
    std::wstring program;    // for the log
    Step step = Step::Front;
    ULONGLONG began = 0, sentMs = 0;
} g_snap;
UINT_PTR g_timer = 0;
bool g_toldAdmin = false, g_toldOther = false;

bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
ULONGLONG Ms() { return GetTickCount64() - g_snap.began; }
const char* Name() { return g_snap.half == DropPlace::Left ? "left" : g_snap.half == DropPlace::Right ? "right" : g_snap.half == DropPlace::Top ? "top" : "bottom"; }

bool Snapped() {   // to the half that was asked for. Left and right come in one step, so there is nothing to tell apart
    const HWND w = g_snap.window;
    if (!IsWindowArranged(w) || IsZoomed(w)) return false;
    if (g_snap.half == DropPlace::Left || g_snap.half == DropPlace::Right) return true;
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT r = VisibleFrame(w);
    return g_snap.half == DropPlace::Top ? r.bottom < mi.rcWork.bottom - kClearPx : r.top > mi.rcWork.top + kClearPx;
}

void End(bool snapped) {
    if (g_timer) KillTimer(nullptr, std::exchange(g_timer, 0));
    const auto done = std::exchange(g_snap, {}).done;   // over before anyone hears of it: they may begin the next one
    if (done) done(snapped);
}

void Fail(const char* why, bool admin = false) {
    Log("snap: %ls %s: %s after %llu ms", g_snap.program.c_str(), Name(), why, Ms());
    if (!std::exchange(admin ? g_toldAdmin : g_toldOther, true))
        NotifyStart(admin ? L"Windows doesn't let metro11 snap apps that run as administrator." : L"Windows didn't snap this app.", L"The app isn't snapped");
    End(false);
}

// Win and the arrow go down and up again in one call, so nothing of the user's comes in between and Win never stays down. With up
// and down the left Alt key is held too, from after Win until before it: so no app opens its menu, and Win alone never counts.
bool SendKeys(WORD arrow) {
    std::vector<WORD> down{VK_LWIN};
    if (arrow == VK_UP || arrow == VK_DOWN) down.push_back(VK_MENU);
    down.push_back(arrow);
    std::vector<INPUT> keys;
    for (const WORD vk : down) keys.push_back(KeyInput(vk, false));
    for (auto it = down.rbegin(); it != down.rend(); ++it) keys.push_back(KeyInput(*it, true));
    const UINT n = UINT(keys.size()), sent = SendInput(n, keys.data(), sizeof(INPUT));
    if (sent && sent < n) SendInput(n / 2, keys.data() + n / 2, sizeof(INPUT));   // cut off: the releases, whatever got through
    return sent == n;
}

void CALLBACK OnTimer(HWND, UINT, UINT_PTR, DWORD) {   // the steps the user tried with snap-trial (Plan 5, Task 2)
    const HWND w = g_snap.window;
    if (!w) return;   // a last tick that was on its way
    if (!IsWindow(w)) {   // nothing to tell: the app has gone
        Log("snap: %ls closed", g_snap.program.c_str());
        return End(false);
    }
    const bool late = Ms() > kLimitMs[int(g_snap.step)];
    switch (g_snap.step) {
    case Step::Front:
        // From the other half, Win+Left would only undo the snap: so not before it is maximized.
        if (GetForegroundWindow() == w && IsZoomed(w)) g_snap.step = Step::Keys;   // with the next tick, as in the trial
        else if (late) Fail(IsZoomed(w) ? "it didn't get the foreground" : "it wasn't maximized");
        return;
    case Step::Top:
        // ponytail: looked at with every tick, as in the trial. There something else, Snap Assist by the look of it, had the
        // foreground by then once in 17 times. An event hook on the window would tell sooner.
        if (!IsWindowArranged(w) || IsZoomed(w)) {
            if (late) Fail("Windows didn't snap it at the top first");
            return;
        }
        [[fallthrough]];
    case Step::Keys: {
        const bool second = g_snap.step == Step::Top;
        if (late) return Fail("a key was held");
        for (const int vk : {VK_LWIN, VK_RWIN, VK_CONTROL, VK_MENU, VK_SHIFT})
            if (Held(vk)) return;
        if (GetForegroundWindow() != w) return Fail(second ? "it lost the foreground at the top" : "it lost the foreground");   // right before the keys: they go to whatever has it
        const WORD arrow = g_snap.half == DropPlace::Left ? VK_LEFT : g_snap.half == DropPlace::Right ? VK_RIGHT : second ? VK_DOWN : VK_UP;
        if (!SendKeys(arrow)) return Fail("Windows took no keys");
        g_snap.sentMs = Ms();
        g_snap.step = g_snap.half == DropPlace::Bottom && !second ? Step::Top : Step::Snapped;
        return;
    }
    case Step::Snapped:
        if (Snapped()) {
            const RECT r = VisibleFrame(w);
            Log("snap: %ls %s: at %ld,%ld-%ld,%ld, keys after %llu ms, snapped after %llu ms", g_snap.program.c_str(), Name(), r.left, r.top,
                r.right, r.bottom, g_snap.sentMs, Ms());
            return End(true);
        }
        if (late) Fail("Windows didn't");
    }
}
}   // namespace

bool CanSnap(HWND w) {
    const LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE);
    // A minimized window's dialogs don't show, but most disable it.
    return (style & WS_THICKFRAME) && (style & WS_MAXIMIZEBOX) && IsWindowEnabled(w) && !OpenDialog(w);
}

void SnapWindow(HWND w, DropPlace half, std::function<void(bool)> done) {
    End(false);
    g_snap = {.window = w, .half = half, .done = std::move(done), .program = ExeName(w), .began = GetTickCount64()};
    // Asked every time, also of a maximized one: only an administrator's window refuses it (error 5). Before anything else, so
    // that such a window stays where it is.
    if (!ShowWindowAsync(w, SW_MAXIMIZE)) {
        const DWORD error = GetLastError();
        return Fail("Windows refused to maximize it", error == ERROR_ACCESS_DENIED);
    }
    if (!GoTo(w, false)) return Fail("Windows refused to bring it to the front");
    g_timer = SetTimer(nullptr, 0, kTickMs, OnTimer);
    if (!g_timer) Fail("there is no timer");
}

void EndSnap() { End(false); }

void StopSnap() {
    EndSnap();
    g_toldAdmin = g_toldOther = false;
}
