#pragma once
#include <windows.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "pixels.h"

inline constexpr UINT kAppsMessage = WM_APP + 4;   // a refresh finished: Apps() has the new list
inline constexpr int kIconPx = 256;                // icons are fetched this big and drawn smaller

// An app from Windows' Apps folder (shell:AppsFolder): the list Windows 11's Start shows (spec 9.5).
struct App {
    std::wstring id;               // the item's ID: shell:AppsFolder\<id> launches it
    std::wstring name;
    std::wstring exe;              // the program it runs (System.Link.TargetParsingPath); empty for packaged apps
    std::wstring packageFullName;  // packaged apps only
    uint32_t tileColor = 0;        // 0xFFRRGGBB; 0: none of its own (or its icon isn't loaded yet), so Start uses the accent
    std::shared_ptr<const Pixels> icon;   // kIconPx square; null until loaded. The next lists share it
};

// Lists the Apps folder on a worker thread, with icons and tile colours for the IDs in `withIcons`, then posts
// kAppsMessage to `notify`. Icons already loaded are reused. If a refresh is running, this one is skipped. If the
// folder lists nothing (the shell isn't ready) or listing it fails, even halfway, the previous list stays.
// ponytail: an app update's new icon shows after metro11 restarts; compare packageFullName if that matters.
void RefreshApps(HWND notify, std::vector<std::wstring> withIcons);
std::shared_ptr<const std::vector<App>> Apps();   // the latest list (empty before the first refresh); any thread
const App* FindApp(const std::vector<App>& apps, std::wstring_view id);   // by ID, any case
