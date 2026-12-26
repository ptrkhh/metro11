#pragma once
#include <cstdint>

// How long the flip waits for the app that opens: from Start (launch_wait.h, start.cpp) and from Windows Search
// (search_opening.h). All of its limits are here, and the tests follow them [C].

// The longest that an app which isn't ready stays covered: by the splash, since its first window came, if that doesn't fill
// the screen; by Search's still picture, since the choice, if no window comes. Longer hides more of a slow app, but also
// keeps the screen still for longer when nothing opens.
inline constexpr uint64_t kCoverLimitMs = 2000;
// For the app to come at all: then the splash goes, and what comes from Search doesn't flip any more.
inline constexpr uint64_t kLaunchLimitMs = 10000;
// For a window that came up from Search to say which app it is: then it is shown without a flip.
inline constexpr uint64_t kNamelessLimitMs = 1000;

static_assert(kCoverLimitMs < kLaunchLimitMs && kNamelessLimitMs < kLaunchLimitMs);
