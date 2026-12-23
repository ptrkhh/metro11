#pragma once
#include <functional>
#include <memory>
#include <vector>
#include "apps.h"
#include "ui.h"

// A starting app's splash: its tile flips over and grows into a full screen of its colour with its icon, which stays
// until the app's window is there and maximized (launch_wait.h). UI thread only.

// Starts `app`, one of `apps`. `tile` is where its tile is (Start DIPs from the monitor's top-left) and `face` its
// drawing. `covered` runs once: when the flip has covered the monitor, or as the splash closes before that.
void OpenSplash(HMONITOR monitor, const App& app, std::shared_ptr<const std::vector<App>> apps, D2D1_RECT_F tile,
                const ui::wuc::SpriteVisual& face, std::function<void()> covered);
// If it has the foreground, that goes to the app's window if it is there, else back to the window from before; if the
// charms have it, it goes there when they close. animate false: at once, also when it is fading already.
void CloseSplash(bool animate);
// The charms bar or the Settings pane lost the foreground to another program's window: it closes [U]. While a splash is
// up, the splash's next look decides: to the starting app, the bar or pane stays open and takes the foreground back [U].
void CharmsLostForeground();
