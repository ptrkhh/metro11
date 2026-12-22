#include "start_palette.h"
#include <cwchar>

std::optional<uint32_t> ParseHexColor(std::wstring_view text) {
    if (text.size() != 7 || text[0] != L'#') return std::nullopt;
    uint32_t rgb = 0;
    for (const wchar_t c : text.substr(1)) {
        const int digit = c >= L'0' && c <= L'9' ? c - L'0'
                          : c >= L'a' && c <= L'f' ? c - L'a' + 10
                          : c >= L'A' && c <= L'F' ? c - L'A' + 10
                                                   : -1;
        if (digit < 0) return std::nullopt;
        rgb = rgb << 4 | uint32_t(digit);
    }
    return 0xFF000000u | rgb;
}

std::wstring HexColor(uint32_t argb) {
    wchar_t text[8];
    swprintf(text, 8, L"#%06X", argb & 0xFFFFFFu);
    return text;
}
