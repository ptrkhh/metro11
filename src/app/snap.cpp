#include "snap.h"
#include <iterator>
#include <string>
#include <utility>
#include "app.h"
#include "files.h"
#include "maximizer.h"
#include "windows.h"

namespace {
constexpr UINT kTickMs = 15;
enum class Step { Front, Keys, Snapped };                // in front and maximized; the user holds no key that would change ours; snapped
constexpr ULONGLONG kLimitMs[] = {500, 1000, 1500};     // each is over so long after the beginning at the latest

struct Snap {
    HWND window = nullptr;   // null: none is under way
    bool left = false;
    std::function<void(bool)> done;
    std::wstring program;    // for the log
    Step step = Step::Front;
    ULONGLONG began = 0, sentMs = 0;
} g_snap;
UINT_PTR g_timer = 0;
bool g_toldAdmin = false, g_toldOther = false;

bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
ULONGLONG Ms() { return GetTickCount64() - g_snap.began; }

void End(bool snapped) {
    if (g_timer) KillTimer(nullptr, std::exchange(g_timer, 0));
    const auto done = std::exchange(g_snap, {}).done;   // over before anyone hears of it: they may begin the next one
    if (done) done(snapped);
}

void Fail(const char* why, bool admin = false) {
    Log("snap: %ls %s: %s after %llu ms", g_snap.program.c_str(), g_snap.left ? "left" : "right", why, Ms());
    if (!std::exchange(admin ? g_toldAdmin : g_toldOther, true))
        NotifyStart(admin ? L"Windows doesn't let metro11 snap apps that run as administrator." : L"Windows didn't snap this app.", L"The app isn't snapped");
    End(false);
}

// Win and the arrow go down and up again in one call, so nothing of the user's comes in between and Win never stays down.
bool SendKeys(bool left) {
    INPUT keys[4]{};
    for (INPUT& k : keys) {
        k.type = INPUT_KEYBOARD;
        k.ki.dwFlags = KEYEVENTF_EXTENDEDKEY;
    }
    keys[0].ki.wVk = keys[3].ki.wVk = VK_LWIN;
    keys[1].ki.wVk = keys[2].ki.wVk = left ? VK_LEFT : VK_RIGHT;
    keys[2].ki.dwFlags |= KEYEVENTF_KEYUP;
    keys[3].ki.dwFlags |= KEYEVENTF_KEYUP;
    const UINT sent = SendInput(UINT(std::size(keys)), keys, sizeof(INPUT));
    if (sent && sent < std::size(keys)) SendInput(2, keys + 2, sizeof(INPUT));   // cut off: the releases, whatever got through
    return sent == std::size(keys);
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
    case Step::Keys:
        if (late) return Fail("a key was held");
        for (const int vk : {VK_LWIN, VK_RWIN, VK_CONTROL, VK_MENU, VK_SHIFT})
            if (Held(vk)) return;
        if (GetForegroundWindow() != w) return Fail("it lost the foreground");   // right before the keys: they go to whatever has it
        if (!SendKeys(g_snap.left)) return Fail("Windows took no keys");
        g_snap.sentMs = Ms();
        g_snap.step = Step::Snapped;
        return;
    case Step::Snapped:
        if (IsWindowArranged(w) && !IsZoomed(w)) {
            const RECT r = VisibleFrame(w);
            Log("snap: %ls %s: at %ld,%ld-%ld,%ld, keys after %llu ms, snapped after %llu ms", g_snap.program.c_str(), g_snap.left ? "left" : "right", r.left, r.top,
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

void SnapWindow(HWND w, bool left, std::function<void(bool)> done) {
    End(false);
    g_snap = {.window = w, .left = left, .done = std::move(done), .program = ExeName(w), .began = GetTickCount64()};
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
