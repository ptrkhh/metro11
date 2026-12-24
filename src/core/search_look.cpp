#include "search_look.h"
#include <format>
#include "files.h"

std::string SearchLook(const Settings& s) {
    return std::format("1 #{:06X} #{:06X} {}", s.startBackground & 0xFFFFFF, s.startAccent & 0xFFFFFF, s.charmsScale);
}

std::filesystem::path SearchLookPath() {
    return DataDir().parent_path() / L"Packages" / L"MicrosoftWindows.Client.CBS_cw5n1h2txyewy" / L"TempState" / L"metro11-search-look.txt";
}

void ShareSearchLook(const Settings& s, const std::filesystem::path& file) {
    std::error_code ec;
    if (std::filesystem::is_directory(file.parent_path(), ec)) WriteFileAtomic(file, SearchLook(s));
}

void UnshareSearchLook() {
    std::error_code ignored;
    std::filesystem::remove(SearchLookPath(), ignored);
}
