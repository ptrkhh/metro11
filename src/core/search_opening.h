#pragma once
#include <cstdint>
#include <optional>
#include "flip_limits.h"

// What has the foreground once Windows Search has lost it, with Start closed (search_flip.h).
enum class SearchFront {
    Hidden,      // none, or a window that isn't on the screen: Windows' own on the way from one to the other, or one that is coming
    App,         // a known app's window, also if it isn't on the screen yet
    Nameless,    // on the screen, and of no known app: it may be a Store app's frame that has no app yet
    Elsewhere    // the window from before Search, one of ours, or Windows' question for an administrator: there is nothing to flip
};
enum class SearchAnswer {
    Cover,       // the picture of the screen covers what comes
    Uncover,     // it has been up long enough, but the app may still come
    Flip,        // to the app's splash
    End
};

// Measured on 2026-12-26: when something opens, Windows' hidden window or the app's, still hidden, comes first, and the app's
// shows 30 to 520 ms later. When Search only closes, the window from before is there at once. [C for the times]
class SearchOpening {
public:
    // `ms`: since Search lost the foreground; the first look is at once. `old`: that window was on the screen before Search.
    SearchAnswer Look(uint64_t ms, SearchFront front, bool old) {
        if (old && (!began_ || ms >= kCoverLimitMs)) return SearchAnswer::End;   // Search only closed, or the user went to that window
        began_ = true;
        if (front == SearchFront::App) return SearchAnswer::Flip;
        if (front == SearchFront::Elsewhere || ms >= kLaunchLimitMs) return SearchAnswer::End;
        if (front != SearchFront::Nameless) nameless_.reset();
        else if (!nameless_) nameless_ = ms;
        if (nameless_ && ms - *nameless_ >= kNamelessLimitMs) return SearchAnswer::End;
        return ms < kCoverLimitMs ? SearchAnswer::Cover : SearchAnswer::Uncover;
    }

private:
    bool began_ = false;
    std::optional<uint64_t> nameless_;   // since when
};
