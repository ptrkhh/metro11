#pragma once
#include <filesystem>
#include <functional>
#include <optional>
#include "stock.h"

// The Windows settings the mode changes. RealWindowsSettings() (system.cpp) uses the real ones; tests pass fakes.
struct WindowsSettings {
    std::function<bool()> readTaskbarAutoHide;
    std::function<bool(bool)> writeTaskbarAutoHide;              // false if not applied
    std::function<std::optional<EdgeSwipes>()> readEdgeSwipes;   // nullopt if unreadable
    std::function<bool(EdgeSwipes)> writeEdgeSwipes;             // live; false if Windows refused or the layout is unknown
    std::function<void(EdgeSwipes)> saveEdgeSwipes;              // registry only: applies at the next sign-in
    std::function<bool()> readSnapAssist;                        // Windows offers apps for the other half after a snap
    std::function<bool(bool)> writeSnapAssist;                   // false if not applied
};
WindowsSettings RealWindowsSettings();

std::filesystem::path BackupPath();   // DataDir()\stock-backup.txt

struct EnterResult {
    bool ok = false;              // false: no backup could be written or an existing one can't be read, so nothing was changed
    bool edgeSwipesOff = false;   // false: Windows' edge swipes were left on
};
// Saves Windows' values to `backup` unless one is already there (it then holds the true originals, for
// example after a crash), then turns taskbar auto-hide on, and Windows' edge swipes and Snap Assist off.
EnterResult EnterMode(const WindowsSettings& w, const std::filesystem::path& backup);
// Writes the backup's values back and deletes the backup. A backup that doesn't parse counts as Windows'
// defaults, as in EnterMode. Edge swipes that can't be restored live are saved for the next sign-in. False,
// with the backup kept, if there is no backup or it can't be read, or a live write failed.
bool ExitMode(const WindowsSettings& w, const std::filesystem::path& backup);
