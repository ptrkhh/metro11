#pragma once
#include <cstdint>
#include <optional>

// When the splash of an app that starts, or that is switched to, goes [C for the times]. The splash looks every 50 ms and
// says what it sees.
struct LaunchLook {
    bool flipped = false;   // the tile's flip has finished
    bool failed = false;    // Windows couldn't start the app, or refused to switch to it
    bool other = false;     // another program's window has the foreground: a launcher, a prompt, or the user moved on
    bool window = false;    // the app's window is there
    bool settled = false;   // and it fills the screen as far as it ever will (maximizer.h's FillsScreen)
    bool front = false;     // the app was open already, and its window is in front, restored. For it, `settled` stays false
};
enum class LaunchAnswer { Wait, Reveal };

class LaunchWait {
public:
    // `nowMs`: the time since the launch. Reveal: once the flip has finished, after a failure, behind another program,
    // when the window of an app that was open already is in front, when a window has been settled for 250 ms in a row, or
    // for one that isn't, kCoverLimitMs after the app's first window was seen (that one may be a small splash of the app's own).
    // After kLaunchLimitMs in any case.
    LaunchAnswer Look(uint64_t nowMs, const LaunchLook& look);

private:
    std::optional<uint64_t> seen_, settled_;   // when the app's first window was seen; since when one has been settled
};
