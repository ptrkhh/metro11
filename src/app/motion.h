#pragma once

// Windows 8.1 motion, starting from WinJS Animations.js (MIT; spec section 10). DIPs and ms. Opacity changes are
// linear; everything else uses the main easing curve. Plan 6 matches them against Windows 8.1 frame by frame.
namespace motion {
inline constexpr float kEaseX1 = 0.1f, kEaseY1 = 0.9f, kEaseX2 = 0.2f, kEaseY2 = 1.0f;   // cubic-bezier(0.1, 0.9, 0.2, 1)
inline constexpr float kPanelDip = 364;   // panels in and out: the charms panes
inline constexpr int kPanelMs = 550;
inline constexpr float kEdgeUiDip = 70;   // edge UI in and out: the charms bar, the switcher
inline constexpr int kEdgeUiMs = 367;
inline constexpr int kSignMs = 5000;      // the sign of an app that wants attention stays so long, while the PC is in use
inline constexpr int kNotchMs = 200;      // the switcher's list, by a notch of the mouse wheel [C]
inline constexpr float kPopupDip = 50;    // popups in: menus
inline constexpr int kPopupMs = 367, kPopupFadeMs = 83;
inline constexpr float kPressScale = 0.975f;   // press down and up: buttons
inline constexpr int kPressMs = 167;
inline constexpr int kFadeInMs = 250, kFadeOutMs = 167;
// Start opening: no measured source; the Windhawk 8.1 Start mod's v1.4 timeline [C]. Groups slide in from the right,
// growing from 0.88, 35 ms apart; the title fades in.
inline constexpr float kStartEnterDip = 110, kStartEnterScale = 0.88f;
inline constexpr int kStartEnterDelayMs = 30, kStartEnterStaggerMs = 35;
inline constexpr int kStartEnterFadeMs = 100, kStartEnterSlideMs = 480, kStartEnterScaleMs = 380;
inline constexpr int kStartTitleDelayMs = 20, kStartTitleFadeMs = 140, kStartBackgroundMs = 100;
// Start closing, measured frame by frame from a Windows 8.1 recording: 320 ms in all. The tiles fade while shrinking
// to 0.64 about the screen centre; the title fades; the background goes last, as the desktop cross-fades in.
inline constexpr float kStartExitScale = 0.64f;
inline constexpr int kStartExitTilesMs = 100, kStartExitTitleMs = 160;
inline constexpr int kStartExitBackgroundDelayMs = 190, kStartExitBackgroundMs = 100;
inline constexpr int kPeekMs = 2000;   // a tile's next notification, up by the tile's height: WinJS's createPeekAnimation
inline constexpr int kTileSlideMs = 200;   // a tile to its new place after a change of the layout [C]
// Dragging a tile [C]: how much it grows as it is lifted, how long it takes into its place when let go, how often the
// others make room somewhere else at most, and how fast Start scrolls under it at the screen's edges (DIP/s).
inline constexpr float kLiftScale = 1.05f;
inline constexpr int kSettleMs = 150, kPlaceMs = 120;
inline constexpr float kDragScroll = 900;
inline constexpr int kPageMs = 367;   // from Start to All Apps and back, when no finger leads: edge UI's time [C]
inline constexpr int kZoomMs = 300;   // to the zoomed-out view and back, when no finger leads; to the letters and back [C]
inline constexpr float kRowsAway = 0.7f, kLettersAway = 1.3f;   // All Apps' rows shrink to this as its letters come, those from this [C]
// Starting an app: its tile turns over while it grows to the whole screen, both on cubic-bezier(0.35, 0, 0.25, 1), so the
// tile's front is seen turning: it is edge-on after 175 ms (on the main curve, after 38). The splash it becomes fades out
// over the app's window [C].
inline constexpr float kFlipX1 = 0.35f, kFlipY1 = 0, kFlipX2 = 0.25f, kFlipY2 = 1;
inline constexpr int kFlipMs = 500, kSplashFadeMs = 200;
// The picture of an open app's window on the tile's back: one that arrives once the back shows fades in.
inline constexpr int kFlipEdgeMs = 175, kPictureFadeMs = 100;
// The corner tip's logo: how long after it appears the shine starts, and how long that takes to cross it, linear [C].
inline constexpr int kShineDelayMs = 500, kShineMs = 600;
}   // namespace motion
