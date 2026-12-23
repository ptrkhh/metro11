#include "typing.h"
#include <cwchar>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>
#include "actions.h"
#include "files.h"
#include "keys.h"

namespace {
constexpr ULONGLONG kSearchLimitMs = 2000;   // less than the holding's own limit (key_hold.h)

bool g_waiting = false;       // for Windows Search
std::wstring g_text;
std::vector<WORD> g_again;    // the AltGr of the first letter: let go for Win + S, pressed again after the text
ULONGLONG g_since = 0;
UINT_PTR g_timer = 0;

bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

bool SearchInFront() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    const HANDLE process = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    if (!process) return false;
    wchar_t path[MAX_PATH] = L"";
    DWORD size = MAX_PATH;
    const bool named = QueryFullProcessImageNameW(process, 0, path, &size) != FALSE;
    CloseHandle(process);
    const wchar_t* name = wcsrchr(path, L'\\');
    return named && name && _wcsicmp(name + 1, L"SearchHost.exe") == 0;
}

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
        if (!why && !SearchInFront()) why = "Windows Search lost the foreground";   // the last thing before sending
        if (!why && !Send(in)) why = "Windows didn't take the keys";
        if (why) {
            std::erase_if(held, [](const INPUT& i) { return !(i.ki.dwFlags & KEYEVENTF_KEYUP); });
            Send(held);
        } else {
            sent = true;
        }
        in.clear();
    } while (!StopHoldingKeys());
    if (why) Log("typing: %s (%s)", sent ? "passed on, but the end dropped" : "dropped", why);
    else Log("typing: passed on to Windows Search");
}

// Every 10 ms or so. Windows sends WM_TIMER only when no key message is waiting, so every character that still came to our
// window is in g_text by now.
void CALLBACK Tick(HWND, UINT, UINT_PTR, DWORD) {
    if (!g_waiting) return;
    if (SearchInFront()) Finish(nullptr);
    else if (GetTickCount64() - g_since >= kSearchLimitMs) Finish("Windows Search didn't come");
}
}   // namespace

void TypeToSearch(HWND window, wchar_t first) {
    if (Down(VK_LWIN) || Down(VK_RWIN) || !HoldKeys()) return;   // no hook: keys.cpp has logged it
    g_waiting = true;
    g_text = first;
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
    if (!Send(in)) return Finish("Windows didn't take the keys");
    g_since = GetTickCount64();
}

bool TypingMessage(UINT msg, WPARAM wp) {
    if (!g_waiting || (msg != WM_KEYDOWN && msg != WM_CHAR)) return false;
    if (msg == WM_KEYDOWN) return true;   // its WM_CHAR follows
    const bool key = (wp == VK_BACK || wp == VK_TAB || wp == VK_RETURN || wp == VK_ESCAPE) && GetKeyState(VK_CONTROL) >= 0;   // not Ctrl + H, I or M
    if (key || (wp >= L' ' && wp != 0x7F)) g_text += wchar_t(wp);
    return true;
}
