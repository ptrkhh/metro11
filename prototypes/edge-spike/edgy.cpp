#include "edgy.h"
#include <windows.h>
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

EdgySettings ReadEdgy(const std::wstring& subkey) {
    return {ReadDword(subkey, L"Left_Edgy_Enabled"), ReadDword(subkey, L"Right_Edgy_Enabled")};
}

void WriteEdgy(const std::wstring& subkey, const EdgySettings& s) {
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
