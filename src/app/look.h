#pragma once
#include <cstdint>

// The Windows 8.1 look (spec section 10; mockups charms.html and visual-style.html, option A). Sizes are DIPs and
// starting values: Plan 6 measures Windows 8.1 references and tunes them here. Colours are 0xAARRGGBB.
namespace look {
inline constexpr wchar_t kFont[] = L"Segoe UI";
inline constexpr wchar_t kIconFont[] = L"Segoe Fluent Icons";   // ships with Windows 11
inline constexpr wchar_t kSymbolFont[] = L"Segoe UI Symbol";     // still has Windows 8's own symbols
inline constexpr uint32_t kText = 0xFFFFFFFF, kDimText = 0x99FFFFFF;
inline constexpr uint32_t kHover = 0x26FFFFFF, kPressed = 0x4DFFFFFF;   // laid over an item
inline constexpr float kSwipeBackDip = 30;   // a drag this far to the right closes the bar or a pane
// On Start and in the switcher:
inline constexpr float kTapSlop = 8;               // a press that moved less is a tap or a hold; more is a pan [C]
inline constexpr unsigned kHoldMs = 500;           // down this long on what has a menu: it opens
inline constexpr float kTouchpadDip = 0.6f;        // DIP per wheel unit for a precision touchpad's fine steps [C]

// Charms bar: solid black, full height, five charms with Start in the middle.
inline constexpr float kBarWidth = 86, kCharmPitch = 100;
inline constexpr float kCharmsFree = 40;   // in Windows' DIPs, at least so much above the first and below the last charm
inline constexpr float kCharmIcon = 30, kCharmIconBox = 40, kCharmIconTop = -34;   // box top, from the charm's centre
inline constexpr float kCharmLabel = 14.67f, kCharmLabelBox = 22, kCharmLabelTop = 10;
inline constexpr uint32_t kBarColor = 0xFF111111;

// Clock box: bottom-left while the bar is open.
inline constexpr float kClockLeft = 48, kClockBottom = 56, kClockHeight = 120, kClockPadX = 24, kClockGap = 16;
inline constexpr float kClockTime = 80, kClockDate = 20, kClockIcon = 22, kClockNumber = 11;
inline constexpr float kClockTimeUp = 0.0625f * kClockTime;   // Segoe UI Light's digits lie so much below the middle of their line
inline constexpr uint32_t kClockColor = 0xE0000000;
// The programs' icons beside it (icon_box.h), in a box of its colour. A picture whose own pixels make up something from
// kIconOwnLeast to kIconOwnMost is drawn in them, any other one as large as kIconPicture.
inline constexpr float kIconPicture = 20, kIconOwnLeast = 16, kIconOwnMost = 24;
// An icon's text, in a box of the clock's colour above it: its size and line [C], at most how wide; the box's pads; from the icon's cell [C].
inline constexpr float kIconText = 12, kIconTextLine = 16, kIconTextWidth = 400, kIconTextPadX = 8, kIconTextPadY = 6, kIconTextGap = 4;

// The switcher's strip: at the left edge, full height, as wide as a picture and its margins. As Windows 8's [U], measured on
// screenshots. Its Start button is as the corner's tip (kStartTip) [U].
inline constexpr float kSwitcherPicture = 94, kSwitcherGap = 10.5f;   // a picture's height; between two, and around them
inline constexpr float kSwitcherBand = 30, kSwitcherName = 12, kSwitcherNamePad = 10;   // the band over a picture's bottom; the name on it: its size; from the band's left and right
inline constexpr uint32_t kSwitcherBandColor = 0xF2333333;   // 95%
inline constexpr float kSwitcherFrame = 3;    // around the picture under the pointer [C]
inline constexpr uint32_t kSwitcherColor = 0xFF111111;
// The sign of an app that wants attention, at the left edge, half way up, at the Switcher size and in the strip's colour: its
// width, with an edge of Start's accent on its right; its height; that edge; the app's icon.
inline constexpr float kSignWidth = 76, kSignHeight = 72, kSignEdge = 4, kSignIcon = 32;

// Settings pane: at the right edge, full height, in Start's background colour.
inline constexpr float kPaneWidth = 346, kPanePad = 32, kPaneTop = 32, kPaneBottom = 32;
inline constexpr float kPaneTitle = 26.67f, kPaneSubtitle = 14.67f, kPaneItem = 18.67f, kPaneSmall = 12;
inline constexpr float kPaneItemHeight = 40;
inline constexpr float kQuickHeight = 72, kQuickGap = 6, kQuickIcon = 24, kQuickValue = 12;
inline constexpr uint32_t kButtonColor = 0x21FFFFFF;   // a button on the Options page, over that colour: 13% white

// Popup menus (Power, account, a tile's): white, as Windows 8.1's.
inline constexpr float kMenuWidth = 180, kMenuItemHeight = 40, kMenuPadX = 16, kMenuPadY = 8, kMenuText = 14.67f;
inline constexpr uint32_t kMenuColor = 0xFFFFFFFF, kMenuTextColor = 0xFF000000;
inline constexpr uint32_t kMenuHover = 0x1F000000, kMenuPressed = 0x40000000;   // laid over an item
inline constexpr float kMenuTick = 16, kMenuTickColumn = 28;   // the tick's size; how far it moves the names to the right [C]
inline constexpr uint32_t kMenuLine = 0x33000000;   // between groups of items [C]
// A tile's notifications at the top of its menu, as the mockup the user chose [U]: the menu's width then; the height of one,
// with a header and a line of text; from the menu's right edge to the texts, and from the time to the header.
inline constexpr float kMenuNotesWidth = 340, kMenuNote = 56, kMenuNotePadY = 8, kMenuNoteLine = 20;
inline constexpr float kMenuNoteRight = 52, kMenuTimeGap = 12;
inline constexpr float kMenuX = 44, kMenuXGlyph = 12;   // the X at the right edge: its width, as high as the notification; its size
inline constexpr uint32_t kMenuNoteColor = 0xFF444444, kMenuTimeColor = 0xFF777777, kMenuXColor = 0xFF555555;

// Start screen (spec 9.5): Windows 8.1's grid (start_grid.h) on a page 120 DIP in from the left (Microsoft's layout
// docs); the rest are starting values from the Windhawk 8.1 Start mod, for Plan 6 to measure.
inline constexpr float kStartLeft = 120, kStartTop = 150;   // the tile area's left margin and least top
inline constexpr float kStartTitle = 56, kStartTitleTop = 36, kStartTitleHeight = 76;   // "Start": Segoe UI Light 42 pt
inline constexpr float kGroupName = 20, kGroupNameAbove = 36, kGroupNameHeight = 28;
inline constexpr float kNameBoxWidth = 280, kNameBoxHeight = 40, kNameBoxPad = 10;   // where a group's name is typed; height and pad [C]
inline constexpr float kTileName = 14.67f, kTilePad = 10, kTileNameHeight = 30;
// An app's notifications on its tile, as the mockup the user chose [U]: a header, and under it the text, in the name's font and size.
inline constexpr float kNoteLeft = 20, kNoteRight = 12, kNoteTop = 12, kNoteTopLarge = 14;   // from the tile's edges
inline constexpr float kNoteHeader = 26, kNoteHeaderLine = 34, kNoteLine = 20;   // the header's size; its line's height; a line of the text
inline constexpr int kNoteLines = 3, kNoteLinesLarge = 2, kNotesLarge = 3;   // lines of text; on a large tile, which shows so many at once
inline constexpr float kNoteStep = 80;   // there, from one to the next
// How many there are, at the bottom right, on the name's line; and on a small tile.
inline constexpr float kNumber = 16, kNumberRight = 12, kNumberGap = 8;   // the gap from a long name [C]
inline constexpr float kNumberSmall = 13, kNumberSmallRight = 6, kNumberSmallBottom = 2, kNumberSmallHeight = 20;
inline constexpr float kIconSmall = 32, kIconMedium = 64, kIconLarge = 96;   // 64 in a medium tile: Microsoft's docs
inline constexpr float kStartButton = 40, kStartButtonsTop = 52, kStartButtonsRight = 48, kStartButtonGap = 8;
// The arrow to All Apps and back, measured on Windows 8.1: its ring, at the left margin, the ring's line, and from the ring to
// the screen's bottom; the arrow's font size. A finger reaches this much further on every side: up to the lowest tiles.
inline constexpr float kArrowRing = 30, kArrowLine = 2, kArrowBottom = 40, kArrow = 15, kArrowReach = 5;
inline constexpr float kNewApps = 14.67f, kNewAppsGap = 10;   // "2 new apps installed" beside it; the gap from the ring
inline constexpr float kNewAppsUp = 1;   // the number's middle, not its line's, is on the ring's
inline constexpr float kZoomButtonEdge = 16;   // the "-" button, from the right and the bottom: clear of the tiles and the corner [C]
inline constexpr float kZoomNameGap = 8;   // zoomed out, between a long name and the next group [C]
inline constexpr float kAccountGap = 24, kUserName = 26.67f, kUserNameWidth = 320;
// All Apps, on Start's margins (app_order.h has how many rows fit). The row and its plate are the plan's, the rest [C].
inline constexpr float kAppRow = 56, kAppColumn = 320, kAppWidth = 300;   // a row's height; from column to column; its width
inline constexpr float kAppPlate = 40, kAppText = 52, kAppName = 14.67f;   // the icon's square; where the name begins; its size
inline constexpr float kAppNew = 12, kAppNewTop = 29;   // "NEW" under the name: its size; its top in the row
inline constexpr float kPlateSharp = 6;   // the plate a starting app flips from is drawn this much larger: it grows 12-fold before it is edge-on
inline constexpr float kAppSort = 20, kAppSortTop = 68, kAppSortGap = 24;   // "by name" beside "Apps", on its baseline: its size; the button's top; the gap
inline constexpr float kAppSortArrow = 12, kAppSortArrowGap = 8;   // the arrow behind it
// The letters of All Apps, from the rows' corner (app_order.h has how many go down a column). The squares are the plan's, the text [C].
inline constexpr float kLetter = 70, kLetterDate = 310, kLetterGap = 10;   // a square's side; its width by date; between two
inline constexpr float kLetterText = 32, kLetterPad = 8;   // at the bottom left. A title too wide for its square ("Other") is smaller
inline constexpr float kDragEdge = 60;   // Start scrolls while a dragged tile's pointer is this near its left or right edge [C]
inline constexpr float kDropBar = 4;   // the width of the bar that shows where a new group goes [C]
inline constexpr uint32_t kWallpaperWash = 0x61;   // the background colour's alpha over the wallpaper, 38% [C]
inline constexpr float kSplashIcon = 128;   // a starting app's icon, in the middle of its splash [C]
inline constexpr float kFlipDepth = 2;   // how far the eye is from the flipping tile, in screen widths: less is deeper [C]
// The bottom-left corner's tip, in Windows' DIPs: a square as tall as the taskbar [U]. The rest [C].
inline constexpr float kStartTip = 48;   // its side when the taskbar can't be measured
inline constexpr float kStartTipLogo = 28.0f / 72;   // the logo's part of the side
inline constexpr uint32_t kStartTipLogoColor = 0xCCFFFFFF;   // at rest; the shine brings it to full white
inline constexpr float kShineBand = 1.0f;   // the band's width, soft edges included, in widths of what it crosses
inline constexpr float kShineLean = 0.5f;   // how far the band leans to the right, per unit of height
}   // namespace look

// Segoe Fluent Icons code points.
namespace glyph {
inline constexpr wchar_t kSearch = 0xE721, kSettings = 0xE713, kWifi = 0xE701, kEthernet = 0xE839;
inline constexpr wchar_t kNoNetwork = 0xEB5E, kWifiLimited = 0xEB63, kEthernetLimited = 0xEB56;   // with an X; with a "!"
inline constexpr wchar_t kBattery0 = 0xE850, kBatteryFull = 0xE83F;   // Battery0..Battery9 are E850..E859
inline constexpr wchar_t kCharging0 = 0xE85A, kCharging9 = 0xE83E, kChargingFull = 0xEA93;   // BatteryCharging0..8 are E85A..E862
inline constexpr wchar_t kVolume = 0xE767, kMute = 0xE74F, kBrightness = 0xE706, kNotifications = 0xE91C;
inline constexpr wchar_t kPower = 0xE7E8, kKeyboard = 0xE765, kProject = 0xEBC6, kBack = 0xE72B;
inline constexpr wchar_t kDesktop = 0xE7F4;   // TVMonitor, for the Desktop tile
inline constexpr wchar_t kTick = 0xE73E;      // CheckMark
inline constexpr wchar_t kMinus = 0xE738;     // Remove
inline constexpr wchar_t kCancel = 0xE711;    // an X
inline constexpr wchar_t kChevron = 0xE70D;   // ChevronDown
inline constexpr wchar_t kDown = 0xE1FD, kUp = 0xE110;   // these two are kSymbolFont's
}   // namespace glyph
