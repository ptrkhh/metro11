#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

struct StartScheme {
    uint32_t background, accent;   // 0xFFRRGGBB
};

// Windows 8.1's 25 Start colour schemes, index 0-24, sampled exactly from Microsoft's image for the
// SystemDefaultBackgroundColor setting (a lossless PNG of each scheme's background with its accent square).
inline constexpr StartScheme kStartSchemes[25] = {
    {0xFF1D1D1D, 0xFF5E5E5E}, {0xFF7C8485, 0xFF303030}, {0xFF8D0017, 0xFFBE0021}, {0xFFA40000, 0xFFF73400},
    {0xFFD34500, 0xFFFF892B}, {0xFFEB9900, 0xFFFFC12C}, {0xFFFFB317, 0xFFFFC91A}, {0xFF7D9B34, 0xFF8ACB00},
    {0xFF418700, 0xFF6DB000}, {0xFF1D5100, 0xFF169900}, {0xFF003C00, 0xFF169900}, {0xFF44A177, 0xFF58CC7D},
    {0xFF008D8F, 0xFF00D1D2}, {0xFF00A8A9, 0xFF00D1D2}, {0xFF009BF0, 0xFF40C3FF}, {0xFF0068B7, 0xFF008EE1},
    {0xFF00509B, 0xFF00ABFF}, {0xFF091A45, 0xFF0075C6}, {0xFF180052, 0xFF4617B4}, {0xFF490090, 0xFF6800B3},
    {0xFF56398A, 0xFFA13BC9}, {0xFF8D37AF, 0xFFBD56E5}, {0xFF8C005A, 0xFFC02883}, {0xFFAB0064, 0xFFF900A5},
    {0xFFEA0098, 0xFFFF5FDC},
};
inline constexpr int kDefaultScheme = 18;   // dark purple with a purple accent [U, 2026-12-19]

std::optional<uint32_t> ParseHexColor(std::wstring_view text);   // "#RRGGBB", any case -> 0xFFRRGGBB
std::wstring HexColor(uint32_t argb);                             // 0xFFRRGGBB -> "#RRGGBB"
