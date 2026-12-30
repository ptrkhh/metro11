#pragma once
#include <windows.h>
#include <shtypes.h>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "pixels.h"
#include "start_layout.h"

inline constexpr UINT kAppsMessage = WM_APP + 4;   // Apps() has a new list; wParam 1: with every date that can be known
inline constexpr int kIconPx = 256;                // icons are fetched this big and drawn smaller

// An app from Windows' Apps folder (shell:AppsFolder): the list Windows 11's Start shows (spec 9.5).
struct App {
    std::wstring id;               // the item's ID: shell:AppsFolder\<id> launches it
    std::wstring name;
    std::wstring exe;              // the program it runs (System.Link.TargetParsingPath); empty for packaged apps
    std::wstring arguments;        // what its shortcut gives that program (System.Link.Arguments); mostly empty
    std::wstring packageFullName;  // packaged apps only
    uint32_t tileColor = 0;        // 0xFFRRGGBB; 0: none of its own (or its icon isn't loaded yet), so Start uses the accent
    std::wstring webAddress;       // a web app's that Edge installed: its start address (or its icon isn't loaded yet)
    std::shared_ptr<const Pixels> icon;   // kIconPx square; null until loaded. The next lists share it
    int64_t installed = 0;         // Unix time; 0: unknown (or not looked up yet)
};

// Lists the Apps folder on a worker thread, and publishes the list step by step, each time posting kAppsMessage to
// `notify`: bare, if there is no list yet; with icons and tile colours for the IDs in `pinned` (none: a first run, so for
// FirstRunPins), wParam 0 for both; with the dates, wParam 1; and if icons are still missing, once more with those, also
// wParam 1. The first time, with 186 apps, the bare list takes 0.4 s, the dates 0.1-0.3 s and all icons 3-6 s, or about
// 20 s while every core is busy; a later refresh takes 0.7-0.8 s. What the previous list has is taken from it. If a
// refresh is running, this one is skipped. If the folder lists nothing (the shell isn't ready) or listing it fails, even
// halfway, the previous list stays and nothing is posted.
// ponytail: an app update's new icon shows after metro11 restarts; compare packageFullName if that matters.
void RefreshApps(HWND notify, std::vector<std::wstring> pinned);
std::shared_ptr<const std::vector<App>> Apps();   // the latest list (empty before the first refresh); any thread
const App* FindApp(const std::vector<App>& apps, std::wstring_view id);   // by ID, any case
StartLayout FirstRunPins(const std::vector<App>& apps);   // FirstRunLayout of this list

// What Windows knows of the installed apps, for notifications.cpp too. They read from the disk: not for the UI thread.
std::wstring KnownFolder(const KNOWNFOLDERID& id);         // empty: there is none
std::vector<std::filesystem::path> StartMenuShortcuts();   // .lnk and .url: the user's and everyone's, with all folders in them
std::optional<std::string> PackageManifest(const std::wstring& packageFullName);   // its AppxManifest.xml
