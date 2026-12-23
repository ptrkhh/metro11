// seen_apps_test.cpp
#include "seen_apps.h"
#include "check.h"

int main() {
    SeenApps s;
    CHECK(SeeApps(s, {{L"a", 100}, {L"b", 0}}, 1000));
    CHECK(s.since == 1000 && s.known.size() == 2 && s.fresh.empty());       // the first time nothing is new
    CHECK(!SeeApps(s, {{L"A", 100}, {L"b", 0}}, 2000) && s.since == 1000);  // any case
    CHECK(SeeApps(s, {{L"a", 100}, {L"new", 1500}, {L"late", 900}, {L"undated", 0}}, 2000));
    CHECK(s.fresh == std::vector<std::wstring>{L"new"});                    // the other two were only listed late
    CHECK(!SeeApps(s, {{L"a", 3000}, {L"new", 1500}}, 4000));               // an update isn't an installation
    CHECK(SeenAppsFromJson(SeenAppsToJson(s)) == s);
    CHECK(AppOpened(s, L"NEW") && s.fresh.empty() && !AppOpened(s, L"new") && !AppOpened(s, L"a"));
    CHECK(!SeeApps(s, {{L"new", 5000}}, 6000));                             // installed again: not new
    CHECK(!SeenAppsFromJson("[]") && !SeenAppsFromJson("{\"since\":\"x\"}") && !SeenAppsFromJson("{\"since\":1,\"new\":3}"));
    CHECK(SeenAppsFromJson("{\"since\":5,\"known\":[1,\"a\"]}")->known == std::vector<std::wstring>{L"a"});
    CHECK(!SeenAppsFromJson(std::string(100000, '[') + std::string(100000, ']')));
}
