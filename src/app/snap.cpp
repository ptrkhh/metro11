#include "snap.h"
#include <format>
#include <iterator>
#include <string>
#include <utility>
#include "actions.h"
#include "app.h"
#include "files.h"
#include "launch.h"
#include "maximizer.h"
#include "same_text.h"
#include "start.h"
#include "ui.h"
#include "windows.h"

namespace {
constexpr UINT kTickMs = 15;
// In front and maximized; the user holds no key that would change ours; for the bottom, the first keys have snapped it at the top;
// snapped.
enum class Step { Front, Keys, Top, Snapped };
constexpr ULONGLONG kLimitMs[][4] = {{500, 1000, 2250, 2500}, {1500, 2000, 2250, 2500}};   // each is over so long after the beginning at the latest; the same with the second try
constexpr ULONGLONG kComesMs = 250;   // to come back to the front takes so long at most
constexpr ULONGLONG kAgainMs = 450;   // so long after the keys nothing comes of them any more. On the device Windows took 78 ms as a rule, 297 ms at most
constexpr LONG kClearPx = 16;         // a snapped window ends at least so far from the edge across, however large it has to be

struct Snap {
    HWND window = nullptr;   // null: none is under way
    DropPlace half = DropPlace::Left;
    HMONITOR monitor = nullptr;   // where it has to be before the keys are sent; null: anywhere
    std::function<void(bool)> done;
    std::wstring program;    // for the log
    Step step = Step::Front;
    ULONGLONG began = 0, sentMs = 0;
    bool second = false;     // the second try has begun: it was brought back to the front, or the keys were sent again
    bool pressed = false;    // and keys were sent since: there is no more to try
    ULONGLONG backMs = 0;    // when it was brought back; 0: it wasn't, or has got there
    HWND next = nullptr;     // this one only makes room for that one, which goes to the other half then, whatever comes of this
} g_snap;
UINT_PTR g_timer = 0;
bool g_toldAdmin = false, g_toldOther = false;

bool KeyHeld() {   // by the user: one that would change our keys, or that Alt+Tab is under way with
    for (const int vk : {VK_LWIN, VK_RWIN, VK_CONTROL, VK_MENU, VK_SHIFT})
        if (GetAsyncKeyState(vk) & 0x8000) return true;
    return false;
}
ULONGLONG Ms() { return GetTickCount64() - g_snap.began; }
// One that only makes room has kAgainMs for its keys, and again after each of them: the next one must not come to the front while
// they can still do something, for they would snap that one, and to the wrong half. They are never sent again.
bool Late() { return g_snap.next ? Ms() - g_snap.sentMs >= kAgainMs : Ms() > kLimitMs[g_snap.second][int(g_snap.step)]; }
const char* Name() { return g_snap.half == DropPlace::Left ? "left" : g_snap.half == DropPlace::Right ? "right" : g_snap.half == DropPlace::Top ? "top" : "bottom"; }

bool Lies(DropPlace half) {   // snapped, and there: its frame changes a moment after Windows says that it is snapped
    const HWND w = g_snap.window;
    if (!IsWindowArranged(w) || IsZoomed(w)) return false;
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT r = VisibleFrame(w), &all = mi.rcWork;
    switch (half) {
    case DropPlace::Left: return r.right < all.right - kClearPx;
    case DropPlace::Right: return r.left > all.left + kClearPx;
    case DropPlace::Top: return r.bottom < all.bottom - kClearPx;
    default: return r.top > all.top + kClearPx;
    }
}

DropPlace Across(DropPlace half) {
    return half == DropPlace::Left ? DropPlace::Right : half == DropPlace::Right ? DropPlace::Left : half == DropPlace::Top ? DropPlace::Bottom : DropPlace::Top;
}

void Begin(HWND w, DropPlace half, HMONITOR monitor, std::function<void(bool)> done, HWND next = nullptr);

void End(bool snapped, bool goOn = true) {   // goOn false: what was to come after it doesn't either
    if (g_timer) KillTimer(nullptr, std::exchange(g_timer, 0));
    Snap was = std::exchange(g_snap, {});   // over before anyone hears of it: they may begin the next one
    if (goOn && IsWindow(was.next)) return Begin(was.next, Across(was.half), was.monitor, std::move(was.done));
    if (was.done) was.done(snapped && !was.next);   // it tells of the one that was dropped
}

void Fail(const char* why, bool admin = false) {
    Log("snap: %ls %s: %s after %llu ms%s", g_snap.program.c_str(), Name(), why, Ms(), g_snap.second ? ", at the second try" : "");
    if (!g_snap.next && !std::exchange(admin ? g_toldAdmin : g_toldOther, true))   // no word of one that only had to make room
        NotifyStart(admin ? L"Windows doesn't let metro11 snap apps that run as administrator." : L"Windows didn't snap this app.", L"The app isn't snapped");
    End(false);
}

std::wstring WhatIs(HWND w) {   // its program and its class, which tell Windows' own windows apart
    wchar_t name[64] = L"";
    GetClassNameW(w, name, int(std::size(name)));
    return w ? std::format(L"{} ({})", ExeName(w), name) : L"nothing";
}

void LogFront() { Log("snap: %ls %s: %ls has the foreground after %llu ms", g_snap.program.c_str(), Name(), WhatIs(GetForegroundWindow()).c_str(), Ms()); }

void BeginSecond(const char* what) {   // the log tells what else was on the screen: maybe that is why
    g_snap.second = true;
    std::wstring others;
    for (const HWND w : WindowsOnScreen())
        if (IsView(w) && !ui::IsOurs(w) && HasPicture(w)) others += L" " + WhatIs(w);
    Log("snap: %ls %s: second try after %llu ms, %s; of Windows' own on the screen:%ls", g_snap.program.c_str(), Name(), Ms(), what, others.empty() ? L" nothing" : others.c_str());
}

// Something of Windows' shell, that can go when the app comes back to the front: Snap Assist, Task View. Not the desktop or the
// taskbar, and no other program's window without a title, a launcher's say: the user may be typing there.
bool InTheWay(HWND front) { return IsView(front) && SameText(ExeName(front), L"explorer.exe"); }

void BringBack() {
    BeginSecond("back to the front");
    g_snap.backMs = Ms();
    if (!ui::Activate(g_snap.window)) Fail("Windows refused to bring it back to the front");
}

// Whether the app has the foreground. If not, something of Windows' own is in the way, and the app is brought back, once: with one of
// the next ticks the snap goes on where it was. Not while a key is held: that would end the user's Alt+Tab. Or this ends it, and the
// log says `why`.
bool InFront(const char* why) {
    const HWND front = GetForegroundWindow();
    if (front == g_snap.window) {
        g_snap.backMs = 0;
        return true;
    }
    const bool inTheWay = InTheWay(front), held = inTheWay && !g_snap.second && KeyHeld();
    if (!Late() && (!front || held || (inTheWay && g_snap.backMs && Ms() - g_snap.backMs < kComesMs))) return false;   // on its way from one to the other
    LogFront();
    if (inTheWay && !g_snap.second && !held) BringBack();
    else Fail(held ? "a key was held" : why);
    return false;
}

// Sends the arrow with Win, unless the user holds a key that would change it. With up and down the left Alt key is held too, from
// after Win until before it: so no app opens its menu, and Win alone never counts.
bool Press(WORD arrow) {
    if (KeyHeld()) {
        if (Late()) Fail("a key was held");
        return false;
    }
    if (!InFront("it lost the foreground")) return false;   // right before the keys: they go to whatever has it
    if (!(arrow == VK_UP || arrow == VK_DOWN ? SendKeys({VK_LWIN, VK_MENU, arrow}) : SendKeys({VK_LWIN, arrow}))) {
        Fail("Windows took no keys");
        return false;
    }
    g_snap.sentMs = Ms();
    g_snap.pressed = g_snap.second;
    return true;
}

WORD FirstArrow() { return g_snap.half == DropPlace::Left ? VK_LEFT : g_snap.half == DropPlace::Right ? VK_RIGHT : VK_UP; }

// The same keys once more, if the last ones left the window where it was. Only then: at the top already, Win+Alt+Up would do
// something else, and Win+Alt+Down restores a maximized window.
void PressAgain(WORD arrow) {
    if (g_snap.next || g_snap.pressed || Ms() - g_snap.sentMs < kAgainMs || !(arrow == VK_DOWN ? Lies(DropPlace::Top) : IsZoomed(g_snap.window))) return;
    if (!InFront("it lost the foreground")) return;
    if (!g_snap.second) return BeginSecond("the same keys again");   // that takes a moment: whether they are still needed, the next tick sees
    if (Press(arrow)) Log("snap: %ls %s: the same keys sent again after %llu ms", g_snap.program.c_str(), Name(), Ms());
}

void CALLBACK OnTimer(HWND, UINT, UINT_PTR, DWORD) {   // the steps the user tried with snap-trial (Plan 5, Task 2)
    const HWND w = g_snap.window;
    if (!w) return;   // a last tick that was on its way
    if (!IsWindow(w)) {   // nothing to tell: the app has gone
        Log("snap: %ls closed", g_snap.program.c_str());
        return End(false);
    }
    const bool late = Late();
    switch (g_snap.step) {
    case Step::Front: {
        // From the other half, Win+Left would only undo the snap: so not before it is maximized.
        const bool here = !g_snap.monitor || MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST) == g_snap.monitor;
        if (GetForegroundWindow() == w && IsZoomed(w) && here) g_snap.step = Step::Keys;   // with the next tick, as in the trial
        else if (late && !here) Fail("it didn't come to this monitor");
        else if (late && !IsZoomed(w)) Fail("it wasn't maximized");
        else if (late) InFront("it didn't get the foreground");
        return;
    }
    case Step::Keys:
        if (Press(FirstArrow())) g_snap.step = g_snap.half == DropPlace::Bottom ? Step::Top : Step::Snapped;
        return;
    case Step::Top: {
        // ponytail: looked at with every tick, as in the trial. There it lost the foreground 4 times in 17, once within 32 ms. An
        // event hook on the window would tell sooner.
        const bool there = IsWindowArranged(w) && !IsZoomed(w);
        if (!InFront(there ? "it lost the foreground at the top" : "it lost the foreground on its way to the top")) return;
        if (there) {
            if (Press(VK_DOWN)) g_snap.step = Step::Snapped;
        } else if (late) {
            Fail("Windows didn't snap it at the top first");
        } else {
            PressAgain(VK_UP);
        }
        return;
    }
    case Step::Snapped:
        if (Lies(g_snap.half)) {
            const RECT r = VisibleFrame(w);
            Log("snap: %ls %s: at %ld,%ld-%ld,%ld, keys after %llu ms, snapped after %llu ms%s", g_snap.program.c_str(), Name(), r.left, r.top,
                r.right, r.bottom, g_snap.sentMs, Ms(), g_snap.second ? ", at the second try" : "");
            return End(true);
        }
        if (late) {
            if (GetForegroundWindow() != w) LogFront();
            Fail("Windows didn't");
        } else {
            PressAgain(g_snap.half == DropPlace::Bottom ? VK_DOWN : FirstArrow());
        }
    }
}

void Begin(HWND w, DropPlace half, HMONITOR monitor, std::function<void(bool)> done, HWND next) {
    g_snap = {.window = w, .half = half, .monitor = monitor, .done = std::move(done), .program = ExeName(w), .began = GetTickCount64(), .next = next};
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

// The app that shows where w leaves room, if it is maximized: it takes the other half (spec 9.7). That is the topmost one on the
// monitor, not counting w, which can be in front of it. Null: there is none, or it can't be snapped.
HWND FullBeside(HWND w, HMONITOR monitor) {
    if (StartOpen()) return nullptr;
    for (const HWND other : SwitchableWindows()) {   // from the top down. A small floating video covers no app
        if (other == w || IsIconic(other) || !HasPicture(other) || (GetWindowLongPtrW(other, GWL_EXSTYLE) & WS_EX_TOPMOST)) continue;
        if (MonitorFromWindow(other, MONITOR_DEFAULTTONEAREST) != monitor) continue;
        if (!IsZoomed(other) || !CanSnap(other) || IsLeftAlone(other)) return nullptr;
        // Nobody makes room for an administrator's window, which can't be snapped: it refuses even this, which changes nothing.
        return SetWindowPos(w, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_ASYNCWINDOWPOS) ? other : nullptr;
    }
    return nullptr;
}
}   // namespace

bool CanSnap(HWND w) {
    const LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE);
    // A minimized window's dialogs don't show, but most disable it.
    return (style & WS_THICKFRAME) && (style & WS_MAXIMIZEBOX) && IsWindowEnabled(w) && !OpenDialog(w);
}

void SnapWindow(HWND w, DropPlace half, HMONITOR monitor, std::function<void(bool)> done) {
    EndSnap();
    if (const HWND full = FullBeside(w, monitor ? monitor : MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST))) Begin(full, Across(half), monitor, std::move(done), w);
    else Begin(w, half, monitor, std::move(done));
}

bool Snapping(HWND w) { return w && (w == g_snap.window || w == g_snap.next); }
void EndSnap() { End(false, false); }

void StopSnap() {
    EndSnap();
    g_toldAdmin = g_toldOther = false;
}
