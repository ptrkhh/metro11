#include "status.h"
#include <winsock2.h>
#include <windows.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <winioctl.h>
#include <ntddvdeo.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Networking.Connectivity.h>
#include <atomic>
#include <cmath>
#include <cwctype>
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

std::wstring DateText() {   // by the format's own text: the flag DATE_MONTHDAY is refused (ERROR_INVALID_FLAGS, build 26300)
    wchar_t format[80] = L"", text[80] = L"";
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SMONTHDAY, format, 80);
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, nullptr, format, text, 80, nullptr);
    return text;
}

// "struct": devicetopology.h (via endpointvolume.h) has an enumerator called Network, which hides the struct's name.
struct Network GetNetwork() {
    using namespace winrt::Windows::Networking::Connectivity;
    struct Network n;
    try {
        const ConnectionProfile p = NetworkInformation::GetInternetConnectionProfile();
        const NetworkConnectivityLevel level = p ? p.GetNetworkConnectivityLevel() : NetworkConnectivityLevel::None;
        if (level == NetworkConnectivityLevel::None) return n;   // also a profile whose connection has just gone
        n.connected = true;
        n.internet = level == NetworkConnectivityLevel::InternetAccess;
        n.wifi = p.IsWlanConnectionProfile();
        n.name = n.wifi ? L"Wi-Fi" : L"Ethernet";   // if Windows keeps the real one to itself
        if (const winrt::hstring name = n.wifi ? p.WlanConnectionProfileDetails().GetConnectedSsid() : p.ProfileName(); !name.empty()) n.name = name;
        if (const NetworkAdapter a = p.NetworkAdapter()) n.adapter = a.NetworkAdapterId();
    } catch (const winrt::hresult_error& e) {
        Log("status: no network details (0x%08lx)", static_cast<unsigned long>(e.code().value));
    }
    return n;
}

std::optional<uint64_t> NetworkBytes(const GUID& adapter) {
    MIB_IF_ROW2 row{};
    if (ConvertInterfaceGuidToLuid(&adapter, &row.InterfaceLuid) != NO_ERROR || GetIfEntry2(&row) != NO_ERROR) return std::nullopt;
    return row.InOctets + row.OutOctets;
}

bool NetworkChanged() {
    using winrt::Windows::Networking::Connectivity::NetworkInformation;
    static std::atomic<bool> changed = true;
    try {
        [[maybe_unused]] static const winrt::event_token told = [] {
            CO_MTA_USAGE_COOKIE mta;   // so that Windows can still tell us once the calling thread has ended
            winrt::check_hresult(CoIncrementMTAUsage(&mta));
            return NetworkInformation::NetworkStatusChanged([](const auto&) { changed = true; });
        }();
    } catch (const winrt::hresult_error&) {
        return true;   // nobody will tell, so look each time
    }
    return changed.exchange(false);
}

Battery GetBattery() {
    SYSTEM_POWER_STATUS s{};
    if (!GetSystemPowerStatus(&s) || (s.BatteryFlag & 128) || s.BatteryLifePercent > 100) return {};   // 128: none
    return {true, s.BatteryLifePercent, s.ACLineStatus == 1};
}

std::optional<Volume> GetVolume() {
    winrt::com_ptr<IMMDeviceEnumerator> devices;
    winrt::com_ptr<IMMDevice> speakers;
    winrt::com_ptr<IAudioEndpointVolume> volume;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(devices.put()))) ||
        FAILED(devices->GetDefaultAudioEndpoint(eRender, eMultimedia, speakers.put())) ||
        FAILED(speakers->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, volume.put_void())))
        return std::nullopt;
    float level = 0;
    BOOL muted = FALSE;
    volume->GetMasterVolumeLevelScalar(&level);
    volume->GetMute(&muted);
    return Volume{int(std::lround(level * 100)), muted != FALSE};
}

std::optional<int> GetBrightness() {   // not from the power scheme: it can keep an older value (probe, 2026-12-30)
    const winrt::file_handle lcd{CreateFileW(L"\\\\.\\LCD", 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr)};
    DISPLAY_BRIGHTNESS b{};
    DWORD size = 0;
    if (!lcd || !DeviceIoControl(lcd.get(), IOCTL_VIDEO_QUERY_DISPLAY_BRIGHTNESS, nullptr, 0, &b, sizeof b, &size, nullptr) || size < sizeof b)
        return std::nullopt;
    return b.ucDisplayPolicy == DISPLAYPOLICY_AC ? b.ucACBrightness : b.ucDCBrightness;
}

std::wstring InputLanguage(HWND window) {
    const HKL layout = GetKeyboardLayout(GetWindowThreadProcessId(window, nullptr));
    wchar_t locale[LOCALE_NAME_MAX_LENGTH] = L"", iso[16] = L"";
    if (!LCIDToLocaleName(MAKELCID(LOWORD(reinterpret_cast<UINT_PTR>(layout)), SORT_DEFAULT), locale,
                          LOCALE_NAME_MAX_LENGTH, 0) ||
        !GetLocaleInfoEx(locale, LOCALE_SISO639LANGNAME2, iso, 16))
        return L"";
    std::wstring s = iso;
    for (wchar_t& c : s) c = wchar_t(std::towupper(c));
    return s;   // "eng" becomes "ENG"
}
