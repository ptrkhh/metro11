#pragma once
#include <cstdint>
#include <optional>

// When a starting app's splash goes [C for the times]. The splash looks every 50 ms and says what it sees.
struct LaunchLook {
    bool flipped = false;   // the tile's flip has finished
    bool failed = false;    // Windows couldn't start the app
    bool other = false;     // another program's window has the foreground: a launcher, a prompt, or the user moved on
    bool window = false;    // the app's window is there
    bool settled = false;   // and forced maximize has nothing left to do for it
};
enum class LaunchAnswer { Wait, Reveal };

class LaunchWait {
public:
    // `nowMs`: the time since the launch. Reveal: once the flip has finished, after a failure, behind another program,
    // when the window has been settled for 250 ms in a row, or 2 s after it was first seen. After 10 s in any case.
    LaunchAnswer Look(uint64_t nowMs, const LaunchLook& look);

private:
    std::optional<uint64_t> seen_, settled_;   // since when the window has been there, and settled
};
