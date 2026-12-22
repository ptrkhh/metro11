#include "start_palette.h"
#include "check.h"

int main() {
    // Windows 8.1's scheme 18 is the default: dark purple with a purple accent [U]
    CHECK(kStartSchemes[kDefaultScheme].background == 0xFF180052u);
    CHECK(kStartSchemes[kDefaultScheme].accent == 0xFF4617B4u);
    for (const StartScheme& s : kStartSchemes) CHECK((s.background >> 24) == 0xFF && (s.accent >> 24) == 0xFF);
    // "#RRGGBB", any case; anything else is no colour
    CHECK(ParseHexColor(L"#4617B4") == 0xFF4617B4u);
    CHECK(ParseHexColor(L"#0182c3") == 0xFF0182C3u);
    CHECK(!ParseHexColor(L"4617B4").has_value());
    CHECK(!ParseHexColor(L"#4617B").has_value());
    CHECK(!ParseHexColor(L"#4617BG").has_value());
    CHECK(!ParseHexColor(L"").has_value());
    CHECK(HexColor(0xFF180052u) == L"#180052");
    CHECK(ParseHexColor(HexColor(0xFFABCDEFu)) == 0xFFABCDEFu);
}
