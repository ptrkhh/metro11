#include "new_apps.h"
#include <windows.h>
#include <algorithm>
#include <ctime>
#include <filesystem>
#include <utility>
#include <vector>
#include "apps.h"
#include "files.h"
#include "same_text.h"
#include "seen_apps.h"

namespace {
bool g_unreadable = false;   // apps.json couldn't be read, or set aside when broken: never saved over

std::filesystem::path SeenPath() { return DataDir() / L"apps.json"; }

SeenApps Load() {   // as LoadLayout: missing starts afresh; broken is renamed to .bad; unreadable is left alone
    const std::filesystem::path file = SeenPath();
    const auto text = ReadWholeFile(file);
    if (!text) {
        std::error_code ec;
        g_unreadable = std::filesystem::exists(file, ec) || ec;
        if (g_unreadable) Log("new apps: apps.json can't be read; nothing is new until the next start");
        return {};
    }
    if (auto seen = SeenAppsFromJson(*text)) return std::move(*seen);
    std::filesystem::path bad = file;
    bad += L".bad";
    g_unreadable = !MoveFileExW(file.c_str(), bad.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (g_unreadable) Log("new apps: apps.json is broken and can't be set aside (error %lu); not saving over it", GetLastError());
    else Log("new apps: apps.json is broken; set aside as .bad");
    return {};
}

SeenApps& Seen() {   // read when first needed
    static SeenApps seen = Load();
    return seen;
}

void Save() {
    if (!WriteFileAtomic(SeenPath(), SeenAppsToJson(Seen()))) Log("new apps: can't save apps.json");
}
}   // namespace

void SeeAppList() {
    SeenApps& seen = Seen();
    if (g_unreadable) return;   // `seen` stays empty, so nothing is new and nothing is saved
    std::vector<InstalledApp> apps;
    for (const App& a : *Apps()) apps.push_back({a.id, a.installed});
    if (!SeeApps(seen, apps, std::time(nullptr))) return;
    Save();
    Log("new apps: %d", NewAppCount());
}

bool IsNewApp(const std::wstring& id) {
    const std::vector<std::wstring>& fresh = Seen().fresh;
    return std::any_of(fresh.begin(), fresh.end(), [&](const std::wstring& x) { return SameText(x, id); });
}

int NewAppCount() {
    const auto apps = Apps();
    return int(std::count_if(apps->begin(), apps->end(), [](const App& a) { return IsNewApp(a.id); }));
}

void NoteAppOpened(const std::wstring& id) {
    SeenApps& seen = Seen();   // unreadable: `since` stays 0, so nothing changes and nothing is saved
    const size_t known = seen.known.size();
    if (AppOpened(seen, id) || seen.known.size() != known) Save();
}
