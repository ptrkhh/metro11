#pragma once
#include <cstdint>

// The Windows 8.1 look (spec section 10; mockups charms.html and visual-style.html, option A). Sizes are DIPs and
// starting values: Plan 6 measures Windows 8.1 references and tunes them here. Colours are 0xAARRGGBB.
namespace look {
inline constexpr wchar_t kFont[] = L"Segoe UI";
inline constexpr wchar_t kIconFont[] = L"Segoe Fluent Icons";   // ships with Windows 11
inline constexpr uint32_t kText = 0xFFFFFFFF, kDimText = 0x99FFFFFF;
inline constexpr uint32_t kHover = 0x26FFFFFF, kPressed = 0x4DFFFFFF;   // laid over an item
inline constexpr float kSwipeBackDip = 30;   // a drag this far to the right closes the bar or a pane

// Charms bar: solid black, full height, three charms around the middle.
inline constexpr float kBarWidth = 86, kCharmPitch = 100;
inline constexpr float kCharmIcon = 30, kCharmIconBox = 40, kCharmIconTop = -34;   // box top, from the charm's centre
inline constexpr float kCharmLabel = 14.67f, kCharmLabelBox = 22, kCharmLabelTop = 10;
inline constexpr uint32_t kBarColor = 0xFF111111;

// Clock box: bottom-left while the bar is open.
inline constexpr float kClockLeft = 48, kClockBottom = 56, kClockHeight = 120, kClockPadX = 24, kClockGap = 16;
inline constexpr float kClockTime = 80, kClockDate = 20, kClockIcon = 22;
inline constexpr uint32_t kClockColor = 0xE0000000;
}   // namespace look

// Segoe Fluent Icons code points.
namespace glyph {
inline constexpr wchar_t kSearch = 0xE721, kSettings = 0xE713, kWifi = 0xE701, kEthernet = 0xE839;
inline constexpr wchar_t kBattery0 = 0xE850, kBatteryFull = 0xE83F;   // Battery0..Battery9 are E850..E859
}   // namespace glyph
