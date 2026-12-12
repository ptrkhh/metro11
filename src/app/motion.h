#pragma once

// Windows 8.1 motion, starting from WinJS Animations.js (MIT; spec section 10). DIPs and ms. Opacity changes are
// linear; everything else uses the main easing curve. Plan 6 matches them against Windows 8.1 frame by frame.
namespace motion {
inline constexpr float kEaseX1 = 0.1f, kEaseY1 = 0.9f, kEaseX2 = 0.2f, kEaseY2 = 1.0f;   // cubic-bezier(0.1, 0.9, 0.2, 1)
inline constexpr float kPanelDip = 364;   // panels in and out: the charms panes
inline constexpr int kPanelMs = 550;
inline constexpr float kEdgeUiDip = 70;   // edge UI in and out: the charms bar
inline constexpr int kEdgeUiMs = 367;
inline constexpr float kPopupDip = 50;    // popups in: menus
inline constexpr int kPopupMs = 367, kPopupFadeMs = 83;
inline constexpr float kPressScale = 0.975f;   // press down and up: buttons
inline constexpr int kPressMs = 167;
inline constexpr int kFadeInMs = 250, kFadeOutMs = 167;
}   // namespace motion
