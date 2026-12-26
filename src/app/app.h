#pragma once
#include <functional>
#include <string>
#include <vector>
#include "settings.h"

inline constexpr wchar_t kAppWindowClass[] = L"metro11-app";   // the watchdog finds the app's window by this class

// The app: hidden window, tray icon, Windows 8 mode. Returns 0 when the user quits.
int RunApp();

// Turns Windows 8 mode on or off and saves the choice (tray menu; Settings pane). UI thread only.
void SetMode(bool on);

// Whatever of ours is up goes, at once: as the mode ends, the display changes, Explorer restarts, and before Lock and Power.
// start false: all but Start. UI thread only.
void CloseEverything(bool start = true);

// The settings in memory (UI thread). ChangeSettings changes them and saves the file; see app.cpp.
const Settings& CurrentSettings();
void ChangeSettings(const std::function<void(Settings&)>& change);

// The options with a few choices, as they are now, for the tray menu and the Settings charm's Options page. `choose` does all
// that a choice needs: it applies at once, also to Start and to the pane if they are open.
struct Choice {
    std::wstring name;             // L"120%"
    const wchar_t* note = L"";     // the tray menu's, after the default
    bool chosen = false;
    std::function<void()> choose;
};
struct Option {
    const wchar_t* name;           // L"Charms size"
    std::vector<Choice> choices;
};
std::vector<Option> Options();

// The tray menu's other commands that the Options page has too.
void ExportToFile();   // the Start layout, see layout_files.h. Both only while the mode is on
void ImportFromFile();
void QuitNow();        // "stop for now": the mode ends, but the setting stays, so the next start enters it again

void NotifyStart(const wchar_t* text, const wchar_t* title = L"Start layout");   // a Windows notification. Never waits
