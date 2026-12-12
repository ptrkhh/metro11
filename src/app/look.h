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

// Settings pane: at the right edge, full height.
inline constexpr float kPaneWidth = 346, kPanePad = 32, kPaneTop = 32, kPaneBottom = 32;
inline constexpr float kPaneTitle = 26.67f, kPaneSubtitle = 14.67f, kPaneItem = 18.67f, kPaneSmall = 12;
inline constexpr float kPaneItemHeight = 40;
inline constexpr float kQuickHeight = 72, kQuickGap = 6, kQuickIcon = 24, kQuickValue = 12;
inline constexpr uint32_t kPaneColor = 0xFF1D1D1D, kQuickColor = 0xFF2E2E2E;

// Popup menus (Power): white, as Windows 8.1's.
inline constexpr float kMenuWidth = 180, kMenuItemHeight = 40, kMenuPadX = 16, kMenuPadY = 8, kMenuText = 14.67f;
inline constexpr uint32_t kMenuColor = 0xFFFFFFFF, kMenuTextColor = 0xFF000000;
inline constexpr uint32_t kMenuHover = 0x1F000000, kMenuPressed = 0x40000000;   // laid over an item
}   // namespace look

// Segoe Fluent Icons code points.
namespace glyph {
inline constexpr wchar_t kSearch = 0xE721, kSettings = 0xE713, kWifi = 0xE701, kEthernet = 0xE839;
inline constexpr wchar_t kBattery0 = 0xE850, kBatteryFull = 0xE83F;   // Battery0..Battery9 are E850..E859
inline constexpr wchar_t kVolume = 0xE767, kMute = 0xE74F, kBrightness = 0xE706, kNotifications = 0xE91C;
inline constexpr wchar_t kPower = 0xE7E8, kKeyboard = 0xE765, kBack = 0xE72B;
}   // namespace glyph
