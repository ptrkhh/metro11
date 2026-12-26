#pragma once
#include <functional>
#include <memory>
#include <vector>
#include "apps.h"
#include "ui.h"

// A starting app's splash: its tile flips over and grows into a full screen of its colour with its icon, which stays
// until the app's window is there and maximized (launch_wait.h). An app that is open already flips the same way, to a
// picture of its window if there is one in time (window_picture.h), and the window comes forward under it. UI thread only.

// Switches to `window`, FindAppWindow's, or starts `app`, one of `apps`, if that is null or can't be restored. `tile` is
// where its tile is (Start DIPs from the monitor's top-left) and `face` its drawing. `covered` runs once: when the flip
// has covered the monitor, or as the splash closes before that.
// With `open`, `app` neither starts nor is switched to: `open` runs instead and opens something in it (a folder in File
// Explorer), and tells a failure to the window `splash` as ShellOpen does. `face` is another app's then, on `faceColor`.
// With both, `window` is coming up by itself: the splash only covers it until it fills the screen, and leaves it the foreground.
// `maximize`: the app's window is maximized, also a snapped one: `window`, or the one that comes, once it is in front. Not if
// MaximizeAnyway refuses it.
void OpenSplash(HMONITOR monitor, const App& app, std::shared_ptr<const std::vector<App>> apps, HWND window, D2D1_RECT_F tile,
                const ui::wuc::SpriteVisual& face, std::function<void()> covered,
                const std::function<void(HWND splash, WPARAM launch)>& open = nullptr, uint32_t faceColor = 0, bool maximize = false);
// If it has the foreground, that goes to the app's window if it is there, else back to the window from before; if the
// charms have it, it goes there when they close. animate false: at once, also when it is fading already.
void CloseSplash(bool animate);
bool SplashOpen();   // not once it is fading
// The charms bar or the Settings pane lost the foreground to another program's window: it closes [U]. While a splash is
// up, the splash's next look decides: to the starting app, the bar or pane stays open and takes the foreground back [U].
void CharmsLostForeground();
