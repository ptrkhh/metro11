#include "typing.h"
#include <algorithm>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>
#include "actions.h"
#include "files.h"
#include "key_hold.h"
#include "keys.h"
#include "pane.h"
#include "panel_place.h"
#include "ui.h"

namespace {
bool g_waiting = false;       // for Windows Search
std::wstring g_text;
std::vector<WORD> g_again;    // the AltGr of the first letter: let go for Win + S, pressed again after the text
SearchWait g_wait;
RestOfWord g_rest;
ULONGLONG g_typed = 0;        // the last character that came for the text
UINT_PTR g_timer = 0;

bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

bool WinDown() { return Down(VK_LWIN) || Down(VK_RWIN); }

INPUT CharInput(wchar_t c, bool up) {
    if (c < L' ') return KeyInput(WORD(c), up);   // Backspace, Tab, Enter, Esc: the same number as their keys
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = c;
    in.ki.dwFlags = KEYEVENTF_UNICODE | (up ? KEYEVENTF_KEYUP : 0);
    return in;
}

bool Send(std::vector<INPUT>& in) {
    return in.empty() || SendInput(UINT(in.size()), in.data(), sizeof(INPUT)) == in.size();
}

// The end of the wait: the text and the held keys go to Windows Search, or with a `why` nowhere. With a keyboard hook in the
// system, real keys can come between the parts of one SendInput, and more are pressed while it runs. So the hook goes on
// holding, and we go on sending until nothing new was held during the last SendInput: every key it lets through after that
// is behind all of ours. Once something is wrong only the held releases are sent, so no key stays down.
void Finish(const char* why) {
    g_waiting = false;
    KillTimer(nullptr, g_timer);
    std::vector<INPUT> in, held;
    for (const wchar_t c : std::exchange(g_text, {})) in.push_back(CharInput(c, false)), in.push_back(CharInput(c, true));
    for (const WORD vk : std::exchange(g_again, {})) in.push_back(KeyInput(vk, false));
    bool sent = false;
    do {
        if (!TakeHeldKeys(held) && !why) why = "the holding of the keys had ended";   // later ones may have gone through already
        in.insert(in.end(), held.begin(), held.end());
        if (!why && WinDown()) why = "the Windows key is down";   // the held letters would be its shortcuts
        if (!why && !IsSearchWindow(GetForegroundWindow())) why = "Windows Search lost the foreground";   // the last thing before sending
        if (!why && !Send(in)) why = "Windows didn't take the keys";
        if (why) {
            std::erase_if(held, [](const INPUT& i) { return !(i.ki.dwFlags & KEYEVENTF_KEYUP); });
            Send(held);
        } else {
            sent = true;
        }
        in.clear();
    } while (!StopHoldingKeys());
    if (why) g_rest.Begin((std::max)(g_typed, LastHeldPress()));   // from the last key, not from the drop
    if (why) Log("typing: %s (%s)", sent ? "passed on, but the end dropped" : "dropped", why);
    else Log("typing: passed on to Windows Search");
}

// Every 10 ms or so. Windows sends WM_TIMER only when no key message is waiting, so every character that still came to our
// window is in g_text by now.
void CALLBACK Tick(HWND, UINT, UINT_PTR, DWORD) {
    if (!g_waiting) return;
    const HWND front = GetForegroundWindow();
    switch (g_wait.Look(IsSearchWindow(front) ? SearchWait::Search : front && !ui::IsOurs(front) ? SearchWait::Another : SearchWait::Ours,
                        GetTickCount64())) {
    case SearchWait::Send: return Finish(nullptr);
    case SearchWait::TooLate: return Finish("Windows Search didn't come");
    case SearchWait::Elsewhere: return Finish("another program came in front");
    case SearchWait::Wait: return;
    }
}
}   // namespace

void TypeToSearch(HWND window, wchar_t first) {
    if (WinDown() || !HoldKeys()) return;   // no hook: keys.cpp has logged it
    g_waiting = true;
    g_text = first;
    g_typed = GetTickCount64();
    // A key the hook let through just before may still be on its way into Windows' key state: a Shift release we would miss,
    // or a letter that would land between our Win and S.
    Sleep(5);
    std::vector<INPUT> in, shift;
    if (Down('S')) in.push_back(KeyInput('S', true));   // the first letter: pressed again while down, it could count as a repeat
    for (const WORD vk : std::initializer_list<WORD>{VK_LSHIFT, VK_RSHIFT}) {   // Win + Shift + S is the screenshot tool
        if (!Down(vk)) continue;
        in.push_back(KeyInput(vk, true));
        shift.push_back(KeyInput(vk, false));
    }
    // AltGr is Ctrl and Alt: with those it wouldn't be Win + S, and the text would arrive as menu keys.
    for (const WORD vk : std::initializer_list<WORD>{VK_LCONTROL, VK_RCONTROL, VK_LMENU, VK_RMENU}) {
        if (!Down(vk)) continue;
        in.push_back(KeyInput(vk, true));
        g_again.push_back(vk);
    }
    in.insert(in.end(), {KeyInput(VK_LWIN, false), KeyInput('S', false), KeyInput('S', true), KeyInput(VK_LWIN, true)});
    in.insert(in.end(), shift.begin(), shift.end());
    g_timer = SetTimer(nullptr, 0, USER_TIMER_MINIMUM, Tick);
    if (!g_timer) return Finish("no timer");
    if (GetForegroundWindow() != window) return Finish("Start wasn't in front");
    PanelTo(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST));
    if (!Send(in)) {   // or only the first of them: Win doesn't stay down
        in = {KeyInput('S', true), KeyInput(VK_LWIN, true)};
        Send(in);
        return Finish("Windows didn't take Win + S");
    }
    g_wait.Start(GetTickCount64());
}

bool TypingMessage(UINT msg, WPARAM wp) {
    if (msg != WM_KEYDOWN && msg != WM_CHAR) return false;
    if (!g_waiting) {   // of a word that was dropped, also Enter and Space do nothing here; Esc and the arrows do
        const ULONGLONG now = GetTickCount64();
        return msg == WM_CHAR ? g_rest.OnChar(now, wchar_t(wp)) : (wp == VK_RETURN || wp == VK_SPACE) && g_rest.Covers(now);
    }
    if (msg == WM_KEYDOWN) return true;   // its WM_CHAR follows
    g_typed = wp == L'\r' || wp == L'\n' ? 0 : GetTickCount64();   // Enter ends the word
    const bool key = (wp == VK_BACK || wp == VK_TAB || wp == VK_RETURN || wp == VK_ESCAPE) && GetKeyState(VK_CONTROL) >= 0;   // not Ctrl + H, I or M
    if (key || (wp >= L' ' && wp != 0x7F)) g_text += wchar_t(wp);
    return true;
}

void SkipWord() { g_rest.Begin(GetTickCount64()); }
void ForgetSkippedWord() { g_rest.Forget(); }
