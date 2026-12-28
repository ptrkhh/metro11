#include <windows.h>
#include <shellapi.h>
#include <array>
#include <utility>
#include "files.h"
#include "mode.h"
#include "taskbar.h"

namespace {
// Windows keeps the live touch settings in win32k; HKCU\...\Wisp\Touch is only its saved copy, so writing the
// registry changes nothing until the next sign-in. Settings > Bluetooth & devices > Touch uses these
// undocumented SystemParametersInfo actions (docs/prototypes/edge-spike-findings.md): 17 DWORDs, Windows' edge
// swipes at [14] (left) and [15] (right). With SPIF_UPDATEINIFILE, win32k writes the 17 registry values itself.
constexpr UINT kSpiGetTouchSettings = 0x92, kSpiSetTouchSettings = 0x93;
// ponytail: still assumed: the struct is 68 bytes (17 DWORDs), win32k saves synchronously inside the SET call,
// and a moved layout with no saved values yet is caught only by the check after a write. A registry-only write
// (ExitMode's fallback, SaveEdgeSwipes) also trips the read-time check until the next sign-in; that fails safe.
constexpr size_t kLeftEdge = 14, kRightEdge = 15;
using TouchSettings = std::array<DWORD, 17>;
constexpr wchar_t kWispTouch[] = L"Software\\Microsoft\\Wisp\\Touch";

std::optional<DWORD> ReadSavedEdge(const wchar_t* name) {
    DWORD v = 0, size = sizeof v;
    if (RegGetValueW(HKEY_CURRENT_USER, kWispTouch, name, RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS)
        return std::nullopt;
    return v;
}

std::optional<TouchSettings> GetTouchSettings() {
    TouchSettings t{};
    if (!SystemParametersInfoW(kSpiGetTouchSettings, sizeof t, t.data(), 0)) return std::nullopt;
    // win32k rewrites the saved values on every write, so on the known layout they equal the live ones; a
    // missing saved value stays "unknown". A mismatch means [14]/[15] moved on this build.
    const auto left = ReadSavedEdge(L"Left_Edgy_Enabled"), right = ReadSavedEdge(L"Right_Edgy_Enabled");
    if ((left && *left != t[kLeftEdge]) || (right && *right != t[kRightEdge])) {
        static bool logged = false;   // read often (every strip refresh): say it once
        if (!std::exchange(logged, true)) Log("edge swipes: saved and live values differ; leaving them alone");
        return std::nullopt;
    }
    return t;
}

bool SetTouchSettings(TouchSettings t) {
    return SystemParametersInfoW(kSpiSetTouchSettings, sizeof t, t.data(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE) != FALSE;
}

std::optional<EdgeSwipes> ReadEdgeSwipes() {
    const auto t = GetTouchSettings();
    if (!t) return std::nullopt;
    return EdgeSwipes{(*t)[kLeftEdge] != 0, (*t)[kRightEdge] != 0};
}

bool WriteEdgeSwipes(EdgeSwipes s) {
    const auto original = GetTouchSettings();
    if (!original) return false;
    TouchSettings t = *original;
    t[kLeftEdge] = s.left ? 1 : 0;
    t[kRightEdge] = s.right ? 1 : 0;
    if (!SetTouchSettings(t)) return false;
    // A different struct layout on some Windows build would have changed another touch setting. win32k
    // just saved the struct, so the saved edge values show whether we hit the right fields.
    if (ReadSavedEdge(L"Left_Edgy_Enabled") != t[kLeftEdge] || ReadSavedEdge(L"Right_Edgy_Enabled") != t[kRightEdge]) {
        if (!SetTouchSettings(*original)) Log("edge swipes: restoring the touch settings failed");
        Log("edge swipes: unknown touch settings layout, left alone");
        return false;
    }
    return true;
}

void SaveEdgeSwipes(EdgeSwipes s) {
    const DWORD left = s.left ? 1 : 0, right = s.right ? 1 : 0;
    RegSetKeyValueW(HKEY_CURRENT_USER, kWispTouch, L"Left_Edgy_Enabled", REG_DWORD, &left, sizeof left);
    RegSetKeyValueW(HKEY_CURRENT_USER, kWispTouch, L"Right_Edgy_Enabled", REG_DWORD, &right, sizeof right);
}

bool ReadTaskbarAutoHide() {
    APPBARDATA abd{sizeof abd};
    return (SHAppBarMessage(ABM_GETSTATE, &abd) & ABS_AUTOHIDE) != 0;
}

bool WriteTaskbarAutoHide(bool on) {
    APPBARDATA abd{sizeof abd};
    abd.hWnd = FindTaskbar();
    if (!abd.hWnd) return false;   // no taskbar: nothing was applied
    abd.lParam = on ? ABS_AUTOHIDE : 0;
    SHAppBarMessage(ABM_SETSTATE, &abd);
    return ReadTaskbarAutoHide() == on;
}

// Settings > System > Multitasking > Snap windows: "When I snap a window, suggest what I can snap next to it". No value: on.
constexpr wchar_t kAdvanced[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced";
bool ReadSnapAssist() {
    DWORD v = 1, size = sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER, kAdvanced, L"SnapAssist", RRF_RT_REG_DWORD, nullptr, &v, &size) != ERROR_SUCCESS || v != 0;
}

bool WriteSnapAssist(bool on) {
    const DWORD v = on ? 1 : 0;
    return RegSetKeyValueW(HKEY_CURRENT_USER, kAdvanced, L"SnapAssist", REG_DWORD, &v, sizeof v) == ERROR_SUCCESS;
}
}   // namespace

WindowsSettings RealWindowsSettings() {
    return {ReadTaskbarAutoHide, WriteTaskbarAutoHide, ReadEdgeSwipes, WriteEdgeSwipes, SaveEdgeSwipes, ReadSnapAssist, WriteSnapAssist};
}
