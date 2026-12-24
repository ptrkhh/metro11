#pragma once
#include <filesystem>
#include <string>
#include "settings.h"

// What the Windhawk mod src/mod/search-look.wh.cpp needs to know: the colours of Start and the charms' size. It runs inside
// Windows Search, which may read no folder of ours: the file goes to Search's own temporary folder. While there is none, the
// mod leaves Search as Windows made it.
std::string SearchLook(const Settings& s);   // "1 #RRGGBB #RRGGBB <scale>": a version, the background, the accent
std::filesystem::path SearchLookPath();
// While the mode is on; leaving it removes the file. Does nothing if this Windows has no such folder.
void ShareSearchLook(const Settings& s, const std::filesystem::path& file = SearchLookPath());
void UnshareSearchLook();
