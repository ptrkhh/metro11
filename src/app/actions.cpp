#include "actions.h"
#include <dwmapi.h>
#include <iterator>
#include <thread>
#include <vector>
#include "app.h"
#include "charms.h"
#include "files.h"
#include "launch.h"
#include "pane.h"
#include "panel_place.h"
#include "start.h"
#include "touch_keyboard.h"
#include "ui.h"

namespace {
constexpr const char* kNames[] = {"Search", "Start", "Settings", "About", "Wi-Fi", "Volume",
                                  "Screen", "Notifications", "Power", "Language", "PC settings", "Exit mode", "Desktop", "Personalize", "Options",
                                  "Touch keyboard", "Second screen", "Click to Do"};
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
        PanelTo(monitor);
        SendKeys({VK_LWIN, 'S'});   // Windows Search [U]
        break;
    case Action::Start:
        StartToggle(monitor);   // ours (spec 9.4)
        break;
    case Action::Settings:
        OpenPane(monitor, Page::Settings);
        break;
    case Action::About:
        OpenPane(monitor, Page::About);
        break;
    case Action::WiFi:   // Windows' network list [U/P]; the pane stays underneath [U]
        KeepPaneForWindowsPanel();
        PanelTo(monitor);
        ShellOpen(L"ms-availablenetworks:", L"the network list");
        break;
    case Action::Volume:   // Quick Settings [P]
    case Action::Screen:
        KeepPaneForWindowsPanel();
        PanelTo(monitor);
        SendKeys({VK_LWIN, 'A'});
        break;
    case Action::Notifications:   // Notification Center [P]
        PanelTo(monitor);
        ShellOpen(L"ms-actioncenter:", L"Notification Center");
        CloseCharms(true);
        if (StartOpen()) ui::RestoreForeground();   // now: as the bar hides, Windows could pick an app, and Start would close
        break;
    case Action::Power:   // our own menu [P]
        OpenPowerMenu();
        break;
    case Action::Language:   // Windows' own switcher; it moves to the next keyboard at once [U]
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
    case Action::TouchKeyboard:   // over the app, or Start [U]
        CloseCharms(true);
        ui::RestoreForeground();
        ToggleTouchKeyboard();
        break;
    case Action::Project:   // Windows' list for a second screen [P]
        KeepPaneForWindowsPanel();
        SendKeys({VK_LWIN, 'P'});
        break;
    case Action::ClickToDo:   // Windows' own; it takes a picture of the screen, so nothing of ours may be on it any more [U]
        AllowSetForegroundWindow(ASFW_ANY);   // now, while the finger on the bar still gives us the right
        ui::RestoreForeground();   // before the bar hides: Windows could pick another app, and Start would close
        CloseCharms(false);
        std::thread([] {
            Sleep(100);
            DwmFlush();
            ShellOpen(L"ms-clicktodo:", L"Click to Do");
        }).detach();
        break;
    }
}
