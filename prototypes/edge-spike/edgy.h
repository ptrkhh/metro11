#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

inline constexpr wchar_t kWispTouchKey[] = L"Software\\Microsoft\\Wisp\\Touch";   // under HKCU

struct EdgySettings {
    std::optional<uint32_t> left, right;   // Left_Edgy_Enabled, Right_Edgy_Enabled; nullopt = value absent
    bool operator==(const EdgySettings&) const = default;
};

// For kWispTouchKey these read and change Windows' live setting (see edgy.cpp); any other
// subkey is a plain HKCU registry key, so tests never touch the real setting.
// Errors other than "value absent" throw.
EdgySettings ReadEdgy(const std::wstring& subkey);
void WriteEdgy(const std::wstring& subkey, const EdgySettings& s);   // registry: nullopt deletes the value
std::string FormatBackup(const EdgySettings& s);                      // "left=0\nright=absent\n"
std::optional<EdgySettings> ParseBackup(const std::string& text);
// Writes the backup only if it doesn't exist yet, then writes {0, 0}.
void TurnOffWindowsSwipes(const std::wstring& subkey, const std::filesystem::path& backup);
// Writes the backup's values back, then deletes it. False if there's no backup or it doesn't parse.
bool RestoreWindowsSwipes(const std::wstring& subkey, const std::filesystem::path& backup);
