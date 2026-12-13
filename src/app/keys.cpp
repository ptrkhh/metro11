#include "keys.h"
#include "files.h"

namespace {
HWND g_target = nullptr;
HANDLE g_thread = nullptr;
DWORD g_threadId = 0;
DWORD g_swallowed = 0;   // hook thread only: the key whose press we took, so its release goes too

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

LRESULT CALLBACK Hook(int code, WPARAM wp, LPARAM lp) {
    const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
    if (code == HC_ACTION && !(k->flags & LLKHF_INJECTED)) {   // injected: MaskWin, our actions, or another tool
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
    if (!hook) Log("keys: can't hook the keyboard (error %lu)", GetLastError());
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {}   // low-level hooks are called inside this loop
    if (hook) UnhookWindowsHookEx(hook);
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
