#include "check.h"
#include "files.h"
#include "search_look.h"

int main() {
    Settings s;
    s.startBackground = 0xFF180052;
    s.startAccent = 0xFF0017B4;
    s.charmsScale = 1.4f;
    CHECK(SearchLook(s) == "1 #180052 #0017B4 1.4");

    const auto dir = std::filesystem::temp_directory_path() / L"metro11-search-look-test", file = dir / L"look.txt";
    std::filesystem::remove_all(dir);
    ShareSearchLook(s, file);   // no such folder: none is made
    CHECK(!std::filesystem::exists(dir));
    std::filesystem::create_directories(dir);
    ShareSearchLook(s, file);
    CHECK(ReadWholeFile(file) == SearchLook(s));
    s.charmsScale = 1;
    ShareSearchLook(s, file);
    CHECK(ReadWholeFile(file) == "1 #180052 #0017B4 1");
    std::filesystem::remove_all(dir);
}
