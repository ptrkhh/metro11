#include "actions.h"
#include <shellapi.h>
#include <initializer_list>
#include <iterator>
#include <vector>
#include "app.h"
#include "charms.h"
#include "files.h"
#include "pane.h"
#include "start.h"

namespace {
INPUT Key(WORD vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (vk == VK_LWIN ? KEYEVENTF_EXTENDEDKEY : 0);
    return in;
}

// Presses the keys in order, then lets go in reverse. Our keyboard hook ignores injected keys.
void SendKeys(std::initializer_list<WORD> keys) {
    std::vector<INPUT> in;
    for (const WORD vk : keys) in.push_back(Key(vk, false));
    for (auto it = std::rbegin(keys); it != std::rend(keys); ++it) in.push_back(Key(*it, true));
    if (SendInput(UINT(in.size()), in.data(), sizeof(INPUT)) != in.size())
        Log("actions: Windows didn't take the keys (error %lu)", GetLastError());
}

void OpenUri(const wchar_t* uri) {
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", uri, nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        Log("actions: can't open %ls", uri);
}

constexpr const char* kNames[] = {"Search", "Start", "Settings", "About", "Wi-Fi", "Volume",
                                  "Screen", "Notifications", "Power", "Keyboard", "PC settings", "Exit mode", "Desktop", "Personalize"};
}   // namespace

void Do(Action action, HMONITOR monitor) {
    Log("action: %s", kNames[int(action)]);
    switch (action) {
    case Action::Search:
        SendKeys({VK_LWIN, 'S'});   // Windows Search [U]
        break;
    case Action::Start:
        StartToggle(monitor);   // ours (spec 9.4); the Win key stays Windows' until the mod (Plan 4d)
        break;
    case Action::Settings:
        OpenPane(monitor, Page::Settings);
        break;
    case Action::About:
        OpenPane(monitor, Page::About);
        break;
    case Action::WiFi:   // Windows' network list [U/P]; the pane stays underneath [U]
        KeepPaneForWindowsPanel();
        OpenUri(L"ms-availablenetworks:");
        break;
    case Action::Volume:   // Quick Settings [P]
    case Action::Screen:
        KeepPaneForWindowsPanel();
        SendKeys({VK_LWIN, 'A'});
        break;
    case Action::Notifications:   // Notification Center [P]
        OpenUri(L"ms-actioncenter:");
        CloseCharms(true);
        break;
    case Action::Power:   // our own menu [P]
        OpenPowerMenu();
        break;
    case Action::Keyboard:   // Windows' own switcher; it moves to the next keyboard at once [U]
        KeepPaneForWindowsPanel();
        SendKeys({VK_LWIN, VK_SPACE});
        break;
    case Action::PcSettings:   // the Settings app [P]
        OpenUri(L"ms-settings:");
        CloseCharms(true);
        break;
    case Action::ExitMode:
        SetMode(false);   // closes everything of ours too
        break;
    case Action::Desktop:   // Start's Desktop tile: like Win+D (spec 9.5)
        SendKeys({VK_LWIN, 'D'});
        break;
    case Action::Personalize:   // Start colours and background [U]
        OpenPane(monitor, Page::Personalize);
        break;
    }
}
