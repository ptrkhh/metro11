#pragma once
#include <windows.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "pixels.h"
#include "start_layout.h"

inline constexpr UINT kAppsMessage = WM_APP + 4;   // Apps() has a new list; wParam 1: complete, with every date and icon
inline constexpr int kIconPx = 256;                // icons are fetched this big and drawn smaller

// An app from Windows' Apps folder (shell:AppsFolder): the list Windows 11's Start shows (spec 9.5).
struct App {
    std::wstring id;               // the item's ID: shell:AppsFolder\<id> launches it
    std::wstring name;
    std::wstring exe;              // the program it runs (System.Link.TargetParsingPath); empty for packaged apps
    std::wstring packageFullName;  // packaged apps only
    uint32_t tileColor = 0;        // 0xFFRRGGBB; 0: none of its own (or its icon isn't loaded yet), so Start uses the accent
    std::shared_ptr<const Pixels> icon;   // kIconPx square; null until loaded. The next lists share it
    int64_t installed = 0;         // Unix time; 0: unknown (or not looked up yet)
};

// Lists the Apps folder on a worker thread, in two rounds. Each publishes a list and posts kAppsMessage to `notify`:
// first with icons and tile colours for the IDs in `pinned` (none: a first run, so for FirstRunPins), then complete:
// with the dates and all other icons, which takes 5-10 s the first time. When there is no list yet, the bare one comes
// before both. What the previous list has is taken from it. If a refresh is running, this one is skipped. If the folder
// lists nothing (the shell isn't ready) or listing it fails, even halfway, the previous list stays and nothing is posted.
// ponytail: an app update's new icon shows after metro11 restarts; compare packageFullName if that matters.
void RefreshApps(HWND notify, std::vector<std::wstring> pinned);
std::shared_ptr<const std::vector<App>> Apps();   // the latest list (empty before the first refresh); any thread
const App* FindApp(const std::vector<App>& apps, std::wstring_view id);   // by ID, any case
StartLayout FirstRunPins(const std::vector<App>& apps);   // FirstRunLayout of this list
