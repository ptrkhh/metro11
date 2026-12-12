#include "status.h"
#include <windows.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include "files.h"

std::wstring TimeText() {
    wchar_t text[64] = L"";
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS | TIME_NOTIMEMARKER, nullptr, nullptr, text, 64);
    return text;
}

std::wstring DayText() {
    wchar_t text[64] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, nullptr, L"dddd", text, 64, nullptr);
    return text;
}

std::wstring DateText() {
    wchar_t text[64] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_MONTHDAY, nullptr, nullptr, text, 64, nullptr);
    return text;
}

Network GetNetwork() {
    using namespace winrt::Windows::Networking::Connectivity;
    Network n;
    try {
        const ConnectionProfile p = NetworkInformation::GetInternetConnectionProfile();
        if (!p) return n;
        n.connected = true;
        n.wifi = p.IsWlanConnectionProfile();
        n.name = std::wstring(n.wifi ? p.WlanConnectionProfileDetails().GetConnectedSsid() : p.ProfileName());
    } catch (const winrt::hresult_error& e) {
        Log("status: no network details (0x%08lx)", static_cast<unsigned long>(e.code().value));
    }
    return n;
}

Battery GetBattery() {
    SYSTEM_POWER_STATUS s{};
    if (!GetSystemPowerStatus(&s) || (s.BatteryFlag & 128) || s.BatteryLifePercent > 100) return {};   // 128: none
    return {true, s.BatteryLifePercent};
}
