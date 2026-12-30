#pragma once
#include <cstdint>
#include <format>
#include <string>

// So many bytes in so many milliseconds, as the clock box says it: "0.3 Mbps", "48 Mbps", "1.2 Gbps". Empty without any time.
inline std::wstring SpeedText(uint64_t bytes, double ms) {
    if (ms <= 0) return L"";
    const double mbps = double(bytes) * 8 / 1000 / ms;
    const bool giga = mbps >= 999.5;   // from where it would round to "1000 Mbps"
    const double n = giga ? mbps / 1000 : mbps;
    return std::format(L"{:.{}f} {}bps", n, n < 9.95 ? 1 : 0, giga ? L'G' : L'M');
}
