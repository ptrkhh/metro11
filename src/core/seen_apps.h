#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Which apps are new (All Apps marks them until they are opened).
struct InstalledApp {
    std::wstring id;
    int64_t installed = 0;   // Unix time; 0: unknown
};
struct SeenApps {
    int64_t since = 0;                         // when metro11 first looked; 0: it hasn't yet
    std::vector<std::wstring> known, fresh;    // fresh: new, and not opened yet
    bool operator==(const SeenApps&) const = default;
};
// Takes in the current list. The first time everything is known, dated or not. Later an app not seen before is new if it
// was installed after `since`, else known: Windows lists some apps late after signing in. One without a date is left out,
// neither known nor new: a later look, with its date, decides. So a list whose dates aren't all there yet does no harm.
// A `since` later than `now` (the clock was wrong) becomes `now`. Returns whether `s` changed. An app that is gone stays
// in `s`.
bool SeeApps(SeenApps& s, const std::vector<InstalledApp>& apps, int64_t now);
// It isn't new any more, and won't be: one not seen before is known from now on (before the first look nothing changes,
// as that knows everything). Returns whether it was new; `s.known` can have grown also if it wasn't.
bool AppOpened(SeenApps& s, std::wstring_view id);
std::string SeenAppsToJson(const SeenApps& s);       // {"version":1,"since":1766500000,"known":["..."],"new":["..."]}
// nullopt if the text isn't a JSON object, or "since", "known" or "new" has the wrong type. Entries that aren't
// strings are skipped; other keys are ignored.
std::optional<SeenApps> SeenAppsFromJson(const std::string& json);
