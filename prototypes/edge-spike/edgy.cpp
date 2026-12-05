#include "edgy.h"
#include <windows.h>
#include <array>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string_view>
#include <system_error>

static std::optional<uint32_t> ReadDword(const std::wstring& subkey, const wchar_t* name) {
    DWORD v = 0, size = sizeof v;
    const LSTATUS r = RegGetValueW(HKEY_CURRENT_USER, subkey.c_str(), name, RRF_RT_REG_DWORD, nullptr, &v, &size);
    if (r == ERROR_FILE_NOT_FOUND) return std::nullopt;   // value or key absent
    if (r != ERROR_SUCCESS) throw std::system_error(r, std::system_category(), "RegGetValueW");
    return v;
}

static void WriteDword(const std::wstring& subkey, const wchar_t* name, std::optional<uint32_t> v) {
    LSTATUS r;
    if (v) {
        const DWORD d = *v;
        r = RegSetKeyValueW(HKEY_CURRENT_USER, subkey.c_str(), name, REG_DWORD, &d, sizeof d);
    } else {
        r = RegDeleteKeyValueW(HKEY_CURRENT_USER, subkey.c_str(), name);
        if (r == ERROR_FILE_NOT_FOUND) r = ERROR_SUCCESS;
    }
    if (r != ERROR_SUCCESS) throw std::system_error(r, std::system_category(), "writing an edge swipe value");
}

// Windows keeps the live touch settings in win32k; HKCU\...\Wisp\Touch is only its saved copy, so
// writing the registry changes nothing until the next sign-in. Settings > Bluetooth & devices > Touch
// uses these undocumented SystemParametersInfo actions instead (found on build 26300 with Process
// Monitor and the disassembly of SettingsHandlers_Touch.dll): 17 DWORDs, edge swipes at [14] and [15].
// With SPIF_UPDATEINIFILE, win32k also writes the 17 registry values itself.
constexpr UINT kSpiGetTouchSettings = 0x92, kSpiSetTouchSettings = 0x93;
constexpr size_t kLeftEdgy = 14, kRightEdgy = 15;
using TouchSettings = std::array<DWORD, 17>;

static TouchSettings GetTouchSettings() {
    TouchSettings t{};
    if (!SystemParametersInfoW(kSpiGetTouchSettings, sizeof t, t.data(), 0))
        throw std::system_error(int(GetLastError()), std::system_category(), "reading the touch settings");
    return t;
}

static void SetTouchSettings(TouchSettings t) {
    if (!SystemParametersInfoW(kSpiSetTouchSettings, sizeof t, t.data(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE))
        throw std::system_error(int(GetLastError()), std::system_category(), "writing the touch settings");
}

static void WriteLive(const EdgySettings& s) {
    const TouchSettings original = GetTouchSettings();
    TouchSettings t = original;
    t[kLeftEdgy] = s.left.value_or(1);   // absent means Windows' default: on
    t[kRightEdgy] = s.right.value_or(1);
    SetTouchSettings(t);
    // A different struct layout on another Windows build would change some other touch setting.
    // win32k just saved the struct, so the saved edge values show whether we hit the right fields.
    if (ReadDword(kWispTouchKey, L"Left_Edgy_Enabled") != t[kLeftEdgy] ||
        ReadDword(kWispTouchKey, L"Right_Edgy_Enabled") != t[kRightEdgy]) {
        SetTouchSettings(original);
        throw std::runtime_error("unknown touch settings layout on this Windows build");
    }
}

EdgySettings ReadEdgy(const std::wstring& subkey) {
    if (subkey == kWispTouchKey) {
        const TouchSettings t = GetTouchSettings();
        return {t[kLeftEdgy], t[kRightEdgy]};
    }
    return {ReadDword(subkey, L"Left_Edgy_Enabled"), ReadDword(subkey, L"Right_Edgy_Enabled")};
}

void WriteEdgy(const std::wstring& subkey, const EdgySettings& s) {
    if (subkey == kWispTouchKey) return WriteLive(s);
    WriteDword(subkey, L"Left_Edgy_Enabled", s.left);
    WriteDword(subkey, L"Right_Edgy_Enabled", s.right);
}

static std::string FormatValue(std::optional<uint32_t> v) { return v ? std::to_string(*v) : "absent"; }

std::string FormatBackup(const EdgySettings& s) {
    return "left=" + FormatValue(s.left) + "\nright=" + FormatValue(s.right) + "\n";
}

static bool ParseValue(std::string_view line, std::string_view prefix, std::optional<uint32_t>& out) {
    if (!line.starts_with(prefix)) return false;
    line.remove_prefix(prefix.size());
    if (line == "absent") {
        out.reset();
        return true;
    }
    uint32_t v;
    const auto [end, ec] = std::from_chars(line.data(), line.data() + line.size(), v);
    if (ec != std::errc() || end != line.data() + line.size()) return false;
    out = v;
    return true;
}

std::optional<EdgySettings> ParseBackup(const std::string& text) {
    std::istringstream in(text);
    std::string left, right;
    EdgySettings s;
    if (std::getline(in, left) && std::getline(in, right) && ParseValue(left, "left=", s.left) &&
        ParseValue(right, "right=", s.right))
        return s;
    return std::nullopt;
}

void TurnOffWindowsSwipes(const std::wstring& subkey, const std::filesystem::path& backup) {
    if (!std::filesystem::exists(backup)) {   // a backup left by an earlier run holds the true originals
        const std::string text = FormatBackup(ReadEdgy(subkey));
        std::filesystem::create_directories(backup.parent_path());
        std::ofstream f(backup, std::ios::binary);
        f << text;
        f.close();
        if (!f) {
            std::error_code ignored;
            std::filesystem::remove(backup, ignored);
            throw std::runtime_error("cannot write the edge swipe backup");
        }
    }
    WriteEdgy(subkey, {0u, 0u});
}

bool RestoreWindowsSwipes(const std::wstring& subkey, const std::filesystem::path& backup) {
    std::ifstream f(backup, std::ios::binary);
    if (!f) return false;
    std::stringstream text;
    text << f.rdbuf();
    f.close();
    const auto s = ParseBackup(text.str());
    if (!s) return false;
    WriteEdgy(subkey, *s);   // throws on failure, so the backup survives
    std::filesystem::remove(backup);
    return true;
}
