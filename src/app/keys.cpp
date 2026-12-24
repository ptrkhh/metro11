#include "keys.h"
#include "files.h"
#include "key_hold.h"
#include <atomic>

namespace {
HWND g_target = nullptr;
HANDLE g_thread = nullptr;
DWORD g_threadId = 0;
DWORD g_swallowed = 0;   // hook thread only: the key whose press we took, so its release goes too
KeyHold g_hold;
std::atomic<ULONGLONG> g_leaveMs = 0;
constexpr UINT kHoldMessage = WM_APP;   // to the hook's thread: a holding began, so look after its time limit

bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

// So that releasing Win doesn't open Start: Windows then sees Win with another key, not Win alone. 0xE8 is an
// unassigned virtual key; AutoHotkey's "menu mask key" uses it for the same reason.
void MaskWin() {
    INPUT in[2]{};
    in[0].type = in[1].type = INPUT_KEYBOARD;
    in[0].ki.wVk = in[1].ki.wVk = 0xE8;
    in[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, in, sizeof(INPUT));
}

INPUT InputOf(const HeldKey& k) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = k.vk;
    in.ki.wScan = k.scan & 0xFF;
    in.ki.dwFlags = (k.up ? KEYEVENTF_KEYUP : 0) | (k.extended ? KEYEVENTF_EXTENDEDKEY : 0);
    return in;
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
        if (!(k->flags & LLKHF_UP) && (k->vkCode == VK_ESCAPE || (k->vkCode == 'S' && (Held(VK_LWIN) || Held(VK_RWIN))))) g_leaveMs = GetTickCount64();
        // First: while keys are held, our own Win + S makes Win look down below.
        if (g_hold.OnKey({WORD(k->vkCode), WORD(k->scanCode), (k->flags & LLKHF_EXTENDED) != 0, (k->flags & LLKHF_UP) != 0}, GetTickCount64())) return 1;
        const bool down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
        // Win is read live, not tracked from its events: a Win release the hook never sees (Win+L, an elevated
        // window in front) would leave a tracked flag stuck. We never take Win events, so the live state is current.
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
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

DWORD WINAPI Run(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);   // answer every key at once: Windows drops hooks that answer late
    g_swallowed = 0;   // a release an earlier hook thread never saw doesn't carry over
    const HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, Hook, GetModuleHandleW(nullptr), 0);
    if (!hook) {
        Log("keys: can't hook the keyboard (error %lu)", GetLastError());
        return 1;   // HoldKeys can't reach this thread then
    }
    UINT_PTR timer = 0;   // only while keys are held
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {   // low-level hooks are called inside this loop
        if (msg.message == kHoldMessage) timer = SetTimer(nullptr, timer, 50, nullptr);
        else if (msg.message == WM_TIMER && EndOldHold(GetTickCount64())) KillTimer(nullptr, timer);
    }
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
