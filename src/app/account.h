#pragma once
#include <windows.h>
#include <memory>
#include <string>
#include "pixels.h"

inline constexpr UINT kAccountMessage = WM_APP + 5;   // the account arrived: CurrentAccount() has it

struct Account {
    std::wstring name;   // the display name
    Pixels picture;      // kAccountPx square; empty when the user has none
};
inline constexpr int kAccountPx = 208;

// Reads the signed-in user's display name and picture on a worker thread (Windows.System.User; research 2026-12-19),
// then posts kAccountMessage to `notify`.
void LoadAccount(HWND notify);
std::shared_ptr<const Account> CurrentAccount();   // empty until loaded; any thread
