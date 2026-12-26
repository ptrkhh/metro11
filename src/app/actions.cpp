#include "actions.h"
#include <iterator>
#include <vector>
#include "app.h"
#include "charms.h"
#include "files.h"
#include "launch.h"
#include "pane.h"
#include "start.h"

namespace {
constexpr const char* kNames[] = {"Search", "Start", "Settings", "About", "Wi-Fi", "Volume",
                                  "Screen", "Notifications", "Power", "Keyboard", "PC settings", "Exit mode", "Desktop", "Personalize", "Options"};
}   // namespace

INPUT KeyInput(WORD vk, bool up) {
    const bool extended = vk == VK_LWIN || vk == VK_RSHIFT || vk == VK_RCONTROL || vk == VK_RMENU || (vk >= VK_LEFT && vk <= VK_DOWN);   // the last: the four arrows
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (extended ? KEYEVENTF_EXTENDEDKEY : 0);
    return in;
}

bool SendKeys(std::initializer_list<WORD> keys) {   // our keyboard hook ignores injected keys
    std::vector<INPUT> in;
    for (const WORD vk : keys) in.push_back(KeyInput(vk, false));
    for (auto it = std::rbegin(keys); it != std::rend(keys); ++it) in.push_back(KeyInput(*it, true));
    const UINT all = UINT(in.size()), sent = SendInput(all, in.data(), sizeof(INPUT));
    if (sent == all) return true;
    Log("actions: Windows took %u of %u keys (error %lu)", sent, all, GetLastError());
    if (sent) SendInput(all / 2, in.data() + all / 2, sizeof(INPUT));   // the releases, whatever got through
    return false;
}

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
        ShellOpen(L"ms-availablenetworks:", L"the network list");
        break;
    case Action::Volume:   // Quick Settings [P]
    case Action::Screen:
        KeepPaneForWindowsPanel();
        SendKeys({VK_LWIN, 'A'});
        break;
    case Action::Notifications:   // Notification Center [P]
        ShellOpen(L"ms-actioncenter:", L"Notification Center");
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
        ShellOpen(L"ms-settings:", L"Windows Settings");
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
    case Action::Options:   // what the tray menu has too [U]
        OpenPane(monitor, Page::Options);
        break;
    }
}
