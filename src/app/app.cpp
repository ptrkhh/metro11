#include "app.h"
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <winrt/Windows.System.h>
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include "account.h"
#include "actions.h"
#include "apps.h"
#include "attention.h"
#include "card.h"
#include "charms.h"
#include "corners.h"
#include "edges.h"
#include "files.h"
#include "keys.h"
#include "layout_files.h"
#include "live_tiles.h"
#include "maximizer.h"
#include "mode.h"
#include "new_apps.h"
#include "notifications.h"
#include "pane.h"
#include "panel_place.h"
#include "program_icons.h"
#include "search_flip.h"
#include "search_look.h"
#include "settings.h"
#include "snap.h"
#include "splash.h"
#include "start.h"
#include "start_background.h"
#include "switcher.h"
#include "taskbar.h"
#include "tray.h"
#include "tray_host.h"
#include "ui.h"

namespace {
constexpr UINT kTrayMessage = WM_APP + 1;
constexpr UINT kCmdExport = 3, kCmdImport = 4;                       // the Start layout, to a file and back
constexpr UINT kCmdToggleMode = 1, kCmdQuit = 2, kCmdChoice = 100;   // from kCmdChoice on: the choices of Options(), in the menu's order
constexpr UINT_PTR kPollTimer = 1;   // the cursor poll: click-through strips and the corners
constexpr UINT_PTR kSigninTimer = 2;   // sign-in: waits for the desktop, then opens Start
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";

HWND g_hwnd = nullptr;
UINT g_taskbarCreated = 0;
HWND g_taskbar = nullptr;   // the taskbar window that took our icon: a new one means Explorer restarted
bool g_adding = false, g_addAgain = false;   // AddTrayIcon's thread is at it; and was asked for once more
bool g_quitting = false;
int g_signinTicks = 0;
Settings g_settings;
Tray g_tray;
bool g_modeApplied = false;   // the mode is running: EnterMode worked, so Windows' originals are saved and auto-hide may be put back

// First run: start with Windows (HKCU Run key). Later: keep an existing entry pointing at this exe up to date
// (the folder moved, or an older command). An entry the user deleted stays deleted.
void UpdateAutostart(bool firstRun) {
    const std::wstring command = L"\"" + ExePath() + L"\" --signin";   // sign-in lands on Start (spec 9.9)
    wchar_t current[MAX_PATH + 16] = L"";
    DWORD size = sizeof current;
    const bool exists =
        RegGetValueW(HKEY_CURRENT_USER, kRunKey, L"metro11", RRF_RT_REG_SZ, nullptr, current, &size) == ERROR_SUCCESS;
    if ((firstRun && !exists) || (exists && command != current))
        RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, L"metro11", REG_SZ, command.c_str(),
                        DWORD((command.size() + 1) * sizeof(wchar_t)));
}

// ponytail: while AddTrayIcon's thread is at it, the icon comes with the old tip, and keeps it until the next change.
void UpdateTip() {
    g_tray.SetTip(g_modeApplied ? L"metro11: Windows 8 mode is on" : L"metro11: Windows 8 mode is off");
}

// Windows' taskbar is hidden while the mode runs with that option, and only then. For wherever one of the two can have changed.
void UpdateTaskbars() {
    static bool hid = true;   // at first: a hide of an earlier run may still be on its way to Explorer
    const bool hide = g_modeApplied && g_settings.hideTaskbar && !g_quitting;
    ShowTaskbars(!hide, std::exchange(hid, hide));
}

// Everything the mode runs besides Windows' own settings. Both are safe to call when already done.
void StartModeUi() {
    StartMaximizer(g_settings.maximizeExclusions);
    StartKeys(g_hwnd);
    RefreshCorners();
    WarmCharms();
    WarmStart(g_hwnd);
    WarmCard();
    WarmSwitcher();
    StartEdges(g_hwnd);
    StartAttention(g_hwnd);
    StartTrayHost(g_hwnd);
    SetTimer(g_hwnd, kPollTimer, 50, nullptr);   // ponytail: a 20 Hz poll; event-driven if battery life suffers
}

void StopModeUi() {
    CloseEverything();
    StopSnap();
    KillTimer(g_hwnd, kPollTimer);
    StopAttention();
    StopEdges();
    StopTrayHost();
    StopKeys();
    StopMaximizer();
}

void EnterModeNow() {
    const EnterResult r = EnterMode(RealWindowsSettings(), BackupPath());
    g_modeApplied = r.ok;
    Log("app: enter mode, ok=%d edgeSwipesOff=%d", r.ok, r.edgeSwipesOff);
    if (!r.ok) {
        g_tray.Notify(L"Windows 8 mode didn't start", L"metro11 couldn't save Windows' own settings, so it changed nothing.");
        return;   // nothing of the mode runs either, as the notice says [U]
    }
    if (!r.edgeSwipesOff)
        g_tray.Notify(L"Windows' edge swipes are still on",
                      L"metro11 can't switch them off on this Windows version. "
                      L"Turn them off in Settings > Bluetooth & devices > Touch.");
    StartModeUi();
    ShareSearchLook(g_settings);
}

void ExitModeNow() {
    g_modeApplied = false;
    UpdateTaskbars();   // first: what follows can wait on Explorer
    StopModeUi();   // open windows stay maximized (spec 9.1)
    UnshareSearchLook();
    const bool ok = ExitMode(RealWindowsSettings(), BackupPath());
    Log("app: exit mode, ok=%d", ok);
    std::error_code ec;
    if (!ok && std::filesystem::exists(BackupPath(), ec))   // no backup just means there was nothing to restore
        g_tray.Notify(L"Windows' settings aren't all back",
                      L"metro11 couldn't restore taskbar auto-hide, the edge swipes or Snap Assist. It tries again the next time it "
                      L"starts; signing out and in also brings the edge swipes back.");
}

// On a thread of its own: it waits on Explorer, behind every program that adds its icon just now, and Start can be open. One at a
// time. The handle is read before the add: a taskbar that appears in between counts as new.
void AddTrayIcon() {
    if (g_quitting) return;
    g_taskbar = nullptr;
    g_addAgain = g_adding;   // the one on its way may have gone to an Explorer that has ended
    if (std::exchange(g_adding, true)) return;
    std::thread([add = g_tray.Add(g_hwnd, kTrayMessage), taskbar = FindTaskbar(),
                 ui = winrt::Windows::System::DispatcherQueue::GetForCurrentThread()] {
        const bool added = add();
        ui.TryEnqueue([added, taskbar] {
            g_adding = false;
            g_taskbar = added ? taskbar : nullptr;
            if (g_quitting) return QuitNow();
            if (!g_addAgain) return;
            const HWND now = FindTaskbar();
            if (now == taskbar) RefreshEdges();   // it was no new Explorer that asked for it again: its display scale can have changed
            if (now != g_taskbar) AddTrayIcon();
        });
    }).detach();
}

// A display, or its scale, changed. Nothing here waits on Explorer.
void OnDisplayChange() {
    CloseEverything(false);   // their places and sizes are the old display's
    RelayoutStart();
    RefreshEdges();
    RefreshCorners();
}

// Everything that has a size of its own is made for it as it opens. So what is open closes, or is made anew where it is: Start,
// and the pane, which the choice may come from.
void Choose(const wchar_t* option, const std::wstring& choice, float Settings::*setting, float value) {
    CloseBar(false);
    CloseSwitcher(false);
    CloseAttention();
    const float start = ui::StartScale();
    ChangeSettings([setting, value](Settings& s) { s.*setting = value; });
    if (ui::StartScale() != start) RelayoutStart();
    RedrawPane();
    Log("app: %ls %ls", option, choice.c_str());
}
}   // namespace

// The one list of all windows of ours that come and go. A new one belongs in here: else it stays up when the mode ends, the
// display changes, Explorer restarts or the PC is locked. (The edge strips, which are always there, go with StopEdges.) A snap
// under way ends too.
void CloseEverything(bool start) {
    EndSnap();
    CloseCard();
    CloseSwitcher(false);   // the strip with its menu, and the corner's hint
    CloseAttention();
    EndSearchFlip();
    PutPanelBack();
    CloseSplash(false);
    // Before a pane or menu that has it hides: Windows could pick an app, and Start would close. Not with Start closed:
    // the app coming forward would make them close themselves, animated.
    if (!start && StartOpen()) ui::RestoreForeground();
    CloseCharms(false);     // the bar with its clock and the programs' icons, the pane, and any menu
    if (start) CloseStart(false);
    ResetStartCorner();     // the tip: Start leaves it if it is closed itself
}

std::vector<Option> Options() {
    struct Kind {
        std::vector<int> choices;
        float one;   // so many of them are 1 in the settings
        const wchar_t *unit, *note;
    };
    const Kind size{{100, 120, 140}, 100, L"%", L" (Windows' scale)"}, start{{80, 100, 120, 140}, 100, L"%", size.note}, width{{2, 4, 6, 8}, 1, L" DIP", L" (default)"}, corner{{12, 24, 36, 48}, 1, L" DIP", width.note};
    const auto option = [](const wchar_t* name, float Settings::*setting, const Kind& kind) {
        Option o{name};
        for (const int n : kind.choices) {
            const std::wstring choice = std::to_wstring(n) + kind.unit;
            const float value = float(n) / kind.one;
            o.choices.push_back({choice, value == Settings{}.*setting ? kind.note : L"", value == g_settings.*setting,
                                 [=] { Choose(name, choice, setting, value); }});
        }
        return o;
    };
    const auto onOff = [](const wchar_t* name, bool Settings::*setting) {
        Option o{name};
        for (const bool on : {false, true}) {
            const wchar_t* const choice = on ? L"On" : L"Off";
            o.choices.push_back({choice, L"", on == g_settings.*setting, [=] {   // nothing of ours that shows changes with it but the pane
                ChangeSettings([=](Settings& s) { s.*setting = on; });
                RedrawPane();
                Log("app: %ls %ls", name, choice);
            }});
        }
        return o;
    };
    return {option(L"Charms size", &Settings::charmsScale, size), option(L"Start size", &Settings::startScale, start),
            option(L"Switcher size", &Settings::switcherScale, size),
            onOff(L"Hide the taskbar", &Settings::hideTaskbar), onOff(L"Battery % and network speed", &Settings::clockNumbers),
            onOff(L"Clear notifications when opening a tile", &Settings::clearNotesOnOpen), option(L"Corner size", &Settings::cornerDip, corner),
            option(L"Side edge width", &Settings::sideStripDip, width)};
}

void ExportToFile() {
    if (!ExportLayout(g_hwnd)) NotifyStart(L"Start has no tiles, so there is nothing to export.");
}

void ImportFromFile() { ImportLayout(g_hwnd); }

void QuitNow() {
    g_quitting = true;
    UpdateTaskbars();   // now: the rest may have to wait
    if (g_adding) {   // an add that came after the removal would leave the icon behind: its result calls this again
        CloseEverything();   // the wait can take seconds: so the tap is seen to have worked
        return;
    }
    if (g_settings.mode) ExitModeNow();
    PostQuitMessage(0);
}

const Settings& CurrentSettings() { return g_settings; }

// Changes settings the UI owns, then saves the file. The file may hold hand edits since start (v1 has no UI for the
// exclusions), so a file that was read and parsed is the base, except for "mode": it mirrors what is applied to Windows,
// so a hand edit of it waits for the next start, and the save writes the live value back. A broken file is set aside as
// .bad and the settings in memory are saved; a missing one is recreated from memory; one that can't be read is left
// alone and not saved over. The side edges' width, the corners' size and the hidden taskbar apply at once, hand edits included.
void ChangeSettings(const std::function<void(Settings&)>& change) {
    const LoadedSettings disk = LoadSettings(SettingsPath());
    if (disk.Parsed()) {
        const bool mode = g_settings.mode;   // the live mode mirrors what Windows has applied: never taken from the file
        g_settings = disk.settings;
        g_settings.mode = mode;
    }
    change(g_settings);
    if (disk.unreadable) Log("app: settings.json can't be read, so the change isn't saved");
    else SaveSettings(SettingsPath(), g_settings);
    SetSideStripWidth(g_settings.sideStripDip);
    SetCornerSize(g_settings.cornerDip);
    ui::SetUiScale(g_settings.charmsScale);
    ui::SetStartScale(g_settings.startScale);
    if (g_modeApplied) ShareSearchLook(g_settings);
    UpdateTaskbars();
}

void NotifyStart(const wchar_t* text, const wchar_t* title) {   // on a thread of its own: the call waits on Explorer, and Start is open
    std::thread([tray = g_tray, text = std::wstring(text), title = std::wstring(title)]() mutable {
        tray.Notify(title.c_str(), text.c_str());
    }).detach();
}

namespace {
void ShowMenu(HWND hwnd, POINT at) {
    static bool showing = false;   // TrackPopupMenuEx runs its own message loop: a second click would nest menus
    if (showing) return;
    showing = true;
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kCmdToggleMode, g_modeApplied ? L"Exit Windows 8 mode" : L"Enter Windows 8 mode");
    std::vector<Option> options = Options();
    std::rotate(options.begin(), options.end() - 1, options.end());   // the side edges' width stays the first one here
    std::vector<std::function<void()>> choose;   // by the command, from kCmdChoice on
    for (const Option& o : options) {
        const HMENU choices = CreatePopupMenu();   // destroyed with the menu
        for (const Choice& c : o.choices) {
            AppendMenuW(choices, MF_STRING | (c.chosen ? MF_CHECKED : 0u), kCmdChoice + choose.size(), (c.name + c.note).c_str());
            choose.push_back(c.choose);
        }
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(choices), o.name);
    }
    const UINT files = g_modeApplied ? MF_STRING : MF_STRING | MF_GRAYED;   // the layout is only loaded with the mode
    AppendMenuW(menu, files, kCmdExport, L"Export Start layout...");
    AppendMenuW(menu, files, kCmdImport, L"Import Start layout...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdQuit, L"Quit");
    SetForegroundWindow(hwnd);   // so the menu closes when the user clicks elsewhere
    const UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
    const UINT cmd = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_BOTTOMALIGN | align, at.x, at.y, hwnd, nullptr);
    DestroyMenu(menu);
    showing = false;
    if (cmd == kCmdToggleMode) SetMode(!g_modeApplied);   // after a failed start the mode is set but not running: Enter tries again
    else if (cmd == kCmdQuit) QuitNow();
    else if (cmd == kCmdExport) ExportToFile();
    else if (cmd == kCmdImport) ImportFromFile();
    else if (cmd >= kCmdChoice) choose[cmd - kCmdChoice]();
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == kTrayMessage) {
        switch (LOWORD(lp)) {
        case WM_CONTEXTMENU:
        case NIN_SELECT:
        case NIN_KEYSELECT:
            ShowMenu(hwnd, {GET_X_LPARAM(wp), GET_Y_LPARAM(wp)});
            break;
        }
        return 0;
    }
    if (g_taskbarCreated && msg == g_taskbarCreated) {   // Explorer restarted, or the primary display's DPI changed
        if (g_taskbar && FindTaskbar() == g_taskbar) {   // only the DPI: Explorer still has our icon and auto-hide
            Log("app: the taskbar's display scale changed");
            OnDisplayChange();
            return 0;
        }
        Log("app: Explorer restarted");
        CloseEverything();   // the calls below wait on the new Explorer: a card would stay over the whole screen for that long, and with Start open the watchdog allows 2-3 s
        AddTrayIcon();
        const WindowsSettings w = RealWindowsSettings();
        if (g_modeApplied && !w.readTaskbarAutoHide()) w.writeTaskbarAutoHide(true);
        return 0;
    }
    if (msg == kKeysMessage) {
        if (!g_modeApplied) return 0;   // a key posted just before StopKeys must not open anything after the mode is off
        if (Shortcut(wp) == Shortcut::Start) {
            static constexpr const char* kWhy[] = {"", "another window came in front", "metro11 didn't answer", "it didn't take our keys"};   // WinPress's order
            if (WinPress(lp) == WinPress::Ours) {
                EndMenu();   // the tray's: it only ends by itself when another program takes the foreground
                StartKey();
            } else if (lp > 0 && lp < LPARAM(std::size(kWhy))) {
                Log("keys: Win: left to Windows: %s", kWhy[lp]);
            }
        } else if (Shortcut(wp) == Shortcut::Charms) {
            CharmsToggle();
        } else if (PaneOpen()) {   // Win+I again closes it
            CloseCharms(true);
            ui::RestoreForeground();
        } else {
            Do(Action::Settings, MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY));
        }
        return 0;
    }
    if (OnShellHook(msg, wp, lp)) return 0;
    if (msg == kAppsMessage) {
        if (wp) SeeAppList();   // before what shows the new ones
        OnAppsChanged();
        return 0;
    }
    if (msg == kIconsMessage) {
        if (!wp) IconsChanged();
        else if (!g_taskbar) AddTrayIcon();   // Explorer has missed ours too
        return 0;
    }
    if (msg == kStartImagesMessage) {
        OnStartImages();
        return 0;
    }
    if (msg == kNotesMessage) {
        OnNotes();
        return 0;
    }
    if (msg == kAccountMessage) {
        RedrawStart();
        return 0;
    }
    if (msg == kLayoutFileMessage) {
        if (const wchar_t* notice = OnLayoutFile(g_modeApplied)) NotifyStart(notice);   // Start can be open
        return 0;
    }
    switch (msg) {
    case WM_TIMER:
        if (wp == kPollTimer) {
            if (g_settings.hideTaskbar) UpdateTaskbars();   // Windows shows it again now and then, and a new Explorer has a new one
            POINT cursor;
            if (GetCursorPos(&cursor)) {   // fails on the secure desktop (UAC, Ctrl+Alt+Del)
                PollCharms(cursor);   // first: PollEdges asks for the mouse's buttons, and only who asks first hears of a short click
                PollEdges(cursor);
                PollCorners(cursor);
                PollPanels();
                PollPane();
                PollAttention();
            } else {
                LoseSwipe();
            }
            // At sign-in: the user opened Start by hand, so that is done, also if they close it before the timer's next tick.
            if (StartOpen() && g_taskbar && !Apps()->empty()) KillTimer(hwnd, kSigninTimer);
        }
        if (wp == kSigninTimer) {   // the desktop is ready once Explorer's taskbar is up and our app list has arrived
            const auto apps = Apps();
            const bool ready = FindTaskbar() && !apps->empty();
            // The bare list comes seconds before the icons: they would redraw every tile under the first touch.
            const bool icons = std::any_of(apps->begin(), apps->end(), [](const App& a) { return a.icon != nullptr; });
            // Opened by hand meanwhile, Start doesn't wait for them: it would open again later, over the app started from it.
            // After a minute it opens without icons too.
            if ((ready && (icons || StartOpen())) || ++g_signinTicks >= 120 || !g_modeApplied) {
                KillTimer(hwnd, kSigninTimer);
                if (ready && g_modeApplied) OpenStart(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY));
                Log("app: sign-in %s", !g_modeApplied ? "found the mode off, so Start stays closed"
                                       : ready        ? "opened Start"
                                                      : "gave up waiting for the desktop");
            } else if (!icons) {
                RefreshStartApps();   // right after sign-in the first listing can come back empty; a no-op while one runs
            }
        }
        return 0;
    case WM_INPUT:   // a touchscreen contact, from the raw-input sink edges.cpp registered
        OnRawTouch(reinterpret_cast<HRAWINPUT>(lp));
        break;       // DefWindowProc frees the input
    case WM_DISPLAYCHANGE:   // a monitor came, went, rotated or changed resolution
        OnDisplayChange();
        return 0;
    case WM_SETTINGCHANGE:
        if (wp == 0x93) RefreshEdges();   // SPI 0x93 (touch settings): Windows' edge swipes may have changed
        if (wp == SPI_SETDESKWALLPAPER) ReloadStartWallpaper();
        break;
    case WM_POINTERDEVICECHANGE:
    case kEdgesRefreshMessage:
        RefreshEdges();
        return 0;
    }
    if (msg == WM_CLOSE) {   // a polite close (taskkill without /f) must not leave a windowless process behind
        QuitNow();
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
}   // namespace

void SetMode(bool on) {
    ChangeSettings([on](Settings& s) { s.mode = on; });
    on ? EnterModeNow() : ExitModeNow();
    UpdateTip();
}

int RunApp() {
    CreateMutexW(nullptr, FALSE, L"Local\\metro11-app");   // held until the process ends
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;
    winrt::init_apartment(winrt::apartment_type::single_threaded);   // the compositor needs an STA thread
    EnableMouseInPointer(TRUE);   // mouse input arrives as WM_POINTER*, like touch and pen
    const LoadedSettings loaded = LoadSettings(SettingsPath());
    g_settings = loaded.settings;
    SetSideStripWidth(g_settings.sideStripDip);
    SetCornerSize(g_settings.cornerDip);
    ui::SetUiScale(g_settings.charmsScale);
    ui::SetStartScale(g_settings.startScale);
    if (!loaded.existed) SaveSettings(SettingsPath(), g_settings);
    UpdateAutostart(!loaded.existed);
    Log("app: start, mode=%d firstRun=%d", g_settings.mode, !loaded.existed);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kAppWindowClass;
    RegisterClassW(&wc);
    g_hwnd = CreateWindowExW(WS_EX_TOOLWINDOW, kAppWindowClass, L"metro11", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                             wc.hInstance, nullptr);
    ui::Init();
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    const HWND taskbar = FindTaskbar();   // before the add, as in AddTrayIcon. Here it is waited for: what follows may have something to tell at the icon
    g_taskbar = g_tray.Add(g_hwnd, kTrayMessage)() ? taskbar : nullptr;
    if (g_settings.mode) EnterModeNow();
    else if (std::filesystem::exists(BackupPath())) ExitModeNow();   // an earlier run left Windows changed
    UpdateTaskbars();   // it can have been killed while the taskbar was hidden
    UpdateTip();   // after the mode starts: the tip follows g_modeApplied
    if (wcsstr(GetCommandLineW(), L" --signin") && g_modeApplied) SetTimer(g_hwnd, kSigninTimer, 500, nullptr);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_tray.Remove();
    Log("app: quit");
    // Not a return: that destroys the statics while detached workers (apps, account, wallpaper, a launch, a file
    // dialog) may still use them, and a crash here would make the watchdog start the app again after Quit.
    _exit(0);
}
