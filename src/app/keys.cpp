#include "keys.h"
#include "files.h"
#include "key_hold.h"
#include "win_tap.h"
#include <atomic>

namespace {
HWND g_target = nullptr;
HANDLE g_thread = nullptr;
DWORD g_threadId = 0;
DWORD g_swallowed = 0;   // hook thread only: the key whose press we took, so its release goes too
WinTap g_tap;            // hook thread only
HWND g_front = nullptr;  // hook thread only: the foreground window as Win went down
KeyHold g_hold;
std::atomic<ULONGLONG> g_leaveMs = 0;
constexpr UINT kHoldMessage = WM_APP;   // to the hook's thread: a holding began, so look after its time limit
constexpr UINT kMouseMessage = WM_APP + 1;   // the same: HookMouse, with its HOOKPROC as the lParam

bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

INPUT InputOf(const HeldKey& k) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = k.vk;
    in.ki.wScan = k.scan & 0xFF;
    in.ki.dwFlags = (k.up ? KEYEVENTF_KEYUP : 0) | (k.extended ? KEYEVENTF_EXTENDEDKEY : 0);
    return in;
}

// So that releasing Win doesn't open Windows' Start: Windows then sees Win with another key, not Win alone. 0xE8 is an
// unassigned virtual key; AutoHotkey's "menu mask key" uses it for the same reason. `release`, if there is one, is Win's,
// and goes behind that. True: Windows took all of it, so the hook must take the real release. False: it must let that one
// through, or Win would stay down.
bool MaskWin(const HeldKey* release = nullptr) {
    INPUT in[3]{InputOf({0xE8, 0, false, false}), InputOf({0xE8, 0, false, true})};
    if (release) in[2] = InputOf(*release);
    const UINT all = release ? 3 : 2;
    UINT sent = SendInput(all, in, sizeof(INPUT));
    if (sent < all) sent += SendInput(all - sent, in + sent, sizeof(INPUT));   // the rest: 0xE8 doesn't stay down either
    return sent == all;
}

// While Win was down, the foreground went from one program's window to another's. Not if one of them is ours: with Win pressed
// twice, quickly, our Start comes or goes during the second press. Nor if there was none for a moment, on the way.
bool FrontChanged() {
    const auto theirs = [](HWND w) { return w && GetWindowThreadProcessId(w, nullptr) != GetWindowThreadProcessId(g_target, nullptr); };
    const HWND now = GetForegroundWindow();
    return now != g_front && theirs(now) && theirs(g_front);
}

// Sees every real key. True: it is the release of Win, pressed alone, and metro11's.
bool TakesWin(const HeldKey& k, ULONGLONG now) {
    const bool tap = g_tap.OnKey(k.vk, k.up, now);
    if (k.vk != VK_LWIN && k.vk != VK_RWIN) return false;
    if (!k.up) {
        if (Held(k.vk)) return false;   // it repeats
        g_front = GetForegroundWindow();
        if (Held(VK_CONTROL) || Held(VK_SHIFT) || Held(VK_MENU)) g_tap.Spoil();
        return false;
    }
    if (!tap) return false;
    const WinPress press = FrontChanged()              ? WinPress::OtherWindow
                           : IsHungAppWindow(g_target) ? WinPress::Hung
                           : !MaskWin(&k)              ? WinPress::KeysRefused
                                                       : WinPress::Ours;
    PostMessageW(g_target, kKeysMessage, WPARAM(Shortcut::Start), LPARAM(press));
    return press == WinPress::Ours;
}

// Ends a holding that is older than it may be, whatever the UI thread is doing. True: none is on any more.
bool EndOldHold(ULONGLONG now) {
    std::vector<HeldKey> keys;
    const bool over = g_hold.Expire(now, keys);
    std::vector<INPUT> releases;
    for (const HeldKey& k : keys)
        if (k.up) releases.push_back(InputOf(k));
    if (!releases.empty()) SendInput(UINT(releases.size()), releases.data(), sizeof(INPUT));
    return over;
}

LRESULT CALLBACK Hook(int code, WPARAM wp, LPARAM lp) {
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
    if (code == HC_ACTION && !(k->flags & LLKHF_INJECTED)) {   // injected: MaskWin, our actions, or another tool
        const HeldKey key{WORD(k->vkCode), WORD(k->scanCode), (k->flags & LLKHF_EXTENDED) != 0, (k->flags & LLKHF_UP) != 0};
        const ULONGLONG now = GetTickCount64();
        if (!key.up && (key.vk == VK_ESCAPE || (key.vk == 'S' && (Held(VK_LWIN) || Held(VK_RWIN))))) g_leaveMs = now;
        // First: while keys are held, our own Win + S makes Win look down below. Win itself is never held.
        const bool held = g_hold.OnKey(key, now), takesWin = TakesWin(key, now);   // both see every key
        if (held || takesWin) return 1;
        const bool down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
        // Win is read live, not tracked from its events: a Win release the hook never sees (Win+L, an elevated
        // window in front) would leave a tracked flag stuck. The live state is current: a release that we take goes to
        // Windows again at once.
        if (!down && k->vkCode == g_swallowed) {
            g_swallowed = 0;
            return 1;
        } else if (down && (Held(VK_LWIN) || Held(VK_RWIN)) && (k->vkCode == 'C' || k->vkCode == 'I') &&
                   !Held(VK_CONTROL) && !Held(VK_MENU) && !Held(VK_SHIFT)) {
            if (g_swallowed != k->vkCode)   // the first press, not auto-repeat
                PostMessageW(g_target, kKeysMessage, WPARAM(k->vkCode == 'C' ? Shortcut::Charms : Shortcut::Settings), 0);
            g_swallowed = k->vkCode;
            MaskWin();
            return 1;
        } else if (down && k->vkCode == g_swallowed) {   // it repeats without Win, and Windows gets that: so also its release
            g_swallowed = 0;
        }
    } else if (code == HC_ACTION && !(k->flags & LLKHF_UP) && k->vkCode != VK_LWIN && k->vkCode != VK_RWIN) {
        // Another tool's key counts as pressed with Win: it can have taken the real one. Our own can't spoil a press of Win
        // alone: 0xE8 comes once that is over, and the others aren't sent while Win is down, or are of something just tapped.
        g_tap.Spoil();
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

DWORD WINAPI Run(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);   // answer every key at once: Windows drops hooks that answer late
    g_swallowed = 0;   // a release an earlier hook thread never saw doesn't carry over
    g_tap = {};
    const HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, Hook, GetModuleHandleW(nullptr), 0);
    if (!hook) {
        Log("keys: can't hook the keyboard (error %lu)", GetLastError());
        return 1;   // HoldKeys can't reach this thread then
    }
    UINT_PTR timer = 0;   // only while keys are held
    HHOOK mouse = nullptr;
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {   // low-level hooks are called inside this loop
        if (msg.message == kHoldMessage) timer = SetTimer(nullptr, timer, 50, nullptr);
        else if (msg.message == WM_TIMER && EndOldHold(GetTickCount64())) KillTimer(nullptr, timer);
        else if (msg.message == kMouseMessage) {
            if (mouse) UnhookWindowsHookEx(mouse);
            const auto proc = reinterpret_cast<HOOKPROC>(msg.lParam);
            mouse = proc ? SetWindowsHookExW(WH_MOUSE_LL, proc, GetModuleHandleW(nullptr), 0) : nullptr;
            if (proc && !mouse) Log("keys: can't hook the mouse (error %lu)", GetLastError());
        }
    }
    if (mouse) UnhookWindowsHookEx(mouse);
    EndOldHold(UINT64_MAX);   // the mode ends: at once
    UnhookWindowsHookEx(hook);
    return 0;
}
}   // namespace

void StartKeys(HWND target) {
    if (g_thread) return;
    g_target = target;
    g_thread = CreateThread(nullptr, 0, Run, nullptr, 0, &g_threadId);
}

void StopKeys() {
    if (!g_thread) return;
    // Fails until the thread has a message queue; it makes one at its first GetMessage.
    while (!PostThreadMessageW(g_threadId, WM_QUIT, 0, 0) && WaitForSingleObject(g_thread, 10) == WAIT_TIMEOUT) {}
    WaitForSingleObject(g_thread, INFINITE);
    CloseHandle(g_thread);
    g_thread = nullptr;
}

void HookMouse(HOOKPROC proc) {
    if (!g_thread) return;
    while (!PostThreadMessageW(g_threadId, kMouseMessage, 0, reinterpret_cast<LPARAM>(proc)) && WaitForSingleObject(g_thread, 10) == WAIT_TIMEOUT) {}   // as above
}

ULONGLONG LastLeaveKey() { return g_leaveMs; }

bool HoldKeys() {
    if (!g_thread) return false;
    g_hold.Start(GetTickCount64());
    if (PostThreadMessageW(g_threadId, kHoldMessage, 0, 0)) return true;
    EndOldHold(UINT64_MAX);
    return false;
}

bool TakeHeldKeys(std::vector<INPUT>& keys) {
    std::vector<HeldKey> held;
    const bool holding = g_hold.Take(held);
    keys.clear();
    for (const HeldKey& k : held) keys.push_back(InputOf(k));
    return holding;
}

bool StopHoldingKeys() { return g_hold.EndIfEmpty(); }

ULONGLONG LastHeldPress() { return g_hold.LastPress(); }
