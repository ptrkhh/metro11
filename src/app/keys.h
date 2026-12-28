#pragma once
#include <windows.h>
#include <vector>

inline constexpr UINT kKeysMessage = WM_APP + 2;   // posted to the app's window; wParam: a Shortcut
enum class Shortcut : WPARAM { Charms = 1, Settings = 2, Start = 3 };
// With Shortcut::Start, lParam: who has this press of Win alone. All but Ours are Windows', and only told for the log, which
// takes too long to write for the hook.
enum class WinPress : LPARAM { Ours, OtherWindow, Hung, KeysRefused };

// While Windows 8 mode is on, Win alone (Start; win_tap.h), Win+C (charms) and Win+I (Settings charm) come to `target` as
// kKeysMessage instead of going to Windows (spec 9.3). A low-level keyboard hook on a thread of its own, so a busy UI
// thread never delays anyone's typing. Keys meant for an elevated app never reach it: the spec's known limit. Nor does it
// take injected ones, so the touch keyboard's Windows key stays Windows' own.
void StartKeys(HWND target);
void StopKeys();
// A low-level mouse hook on that thread too, until StopKeys; null: none any more. Nothing while the keys aren't hooked.
void HookMouse(HOOKPROC proc);
ULONGLONG LastLeaveKey();   // GetTickCount64 of the last press of Esc or Win+S: they close Windows Search with nothing opened

// For typing on Start (typing.h): from HoldKeys on, every real press and release is kept back, in order, except Win and what
// is pressed with it. Injected keys, so also those of the touch keyboard, pass. To end it without a later key overtaking
// the held ones: take and send, until StopHoldingKeys says yes. By itself it ends after 2.5 s, and with StopKeys: then the
// held presses are gone and the releases sent, so a hung app never leaves the keyboard dead or a key down.
bool HoldKeys();                               // not while Win is down. False: there is no hook, so nothing is held
bool TakeHeldKeys(std::vector<INPUT>& keys);   // those so far, for SendInput; the holding goes on. False: it had ended by itself
bool StopHoldingKeys();                        // true: over. False: keys came since the last TakeHeldKeys
ULONGLONG LastHeldPress();                     // GetTickCount64 of the last press that was held
