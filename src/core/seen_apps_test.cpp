// seen_apps_test.cpp
#include "seen_apps.h"
#include "check.h"

int main() {
    SeenApps s;
    CHECK(SeeApps(s, {{L"a", 100}, {L"b", 0}}, 1000));
    CHECK(s.since == 1000 && s.known.size() == 2 && s.fresh.empty());       // the first time nothing is new
    CHECK(!SeeApps(s, {{L"A", 100}, {L"b", 0}}, 2000) && s.since == 1000);  // any case
    CHECK(SeeApps(s, {{L"a", 100}, {L"new", 1500}, {L"late", 900}, {L"undated", 0}}, 2000));
    CHECK(s.fresh == std::vector<std::wstring>{L"new"});                    // "late" was only listed late
    CHECK(s.known == std::vector<std::wstring>{L"a", L"b", L"late"});       // "undated" is neither until its date is known
    SeenApps dated = s;
    CHECK(SeeApps(dated, {{L"undated", 1600}}, 2000) && dated.fresh == std::vector<std::wstring>{L"new", L"undated"});
    dated = s;
    CHECK(SeeApps(dated, {{L"undated", 800}}, 2000) && dated.fresh == s.fresh && dated.known.back() == L"undated");
    CHECK(!SeeApps(s, {{L"a", 3000}, {L"new", 1500}}, 4000));               // an update isn't an installation
    CHECK(SeenAppsFromJson(SeenAppsToJson(s)) == s);
    CHECK(AppOpened(s, L"NEW") && s.fresh.empty() && !AppOpened(s, L"new") && !AppOpened(s, L"a"));
    CHECK(!SeeApps(s, {{L"new", 5000}}, 6000));                             // installed again: not new
    CHECK(!AppOpened(s, L"undated") && s.known.back() == L"undated");       // opened before its date was known
    CHECK(!SeeApps(s, {{L"Undated", 1600}}, 2000));                         // ... so it doesn't become new
    SeenApps twice;                                                         // listed twice in one call: taken in once
    CHECK(SeeApps(twice, {{L"a", 100}, {L"A", 100}}, 1000) && twice.known == std::vector<std::wstring>{L"a"});
    CHECK(SeeApps(twice, {{L"n", 1500}, {L"N", 1500}}, 2000) && twice.fresh == std::vector<std::wstring>{L"n"} && twice.known.size() == 1);
    SeenApps none;
    CHECK(!AppOpened(none, L"a") && none == SeenApps{});                    // before the first look, which knows everything
    SeenApps ahead{5000, {L"a"}, {}};                                       // the clock was wrong at the first look
    CHECK(SeeApps(ahead, {{L"a", 100}}, 3000) && ahead.since == 3000 && !SeeApps(ahead, {{L"a", 100}}, 3000));
    CHECK(SeeApps(ahead, {{L"c", 3500}}, 4000) && ahead.fresh == std::vector<std::wstring>{L"c"} && ahead.since == 3000);
    CHECK(!SeenAppsFromJson("[]") && !SeenAppsFromJson("{\"since\":\"x\"}") && !SeenAppsFromJson("{\"since\":1,\"new\":3}"));
    CHECK(SeenAppsFromJson("{\"since\":5,\"known\":[1,\"a\"]}")->known == std::vector<std::wstring>{L"a"});
    CHECK(!SeenAppsFromJson(std::string(100000, '[') + std::string(100000, ']')));
}
