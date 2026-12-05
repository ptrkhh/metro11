#include "check.h"
#include "files.h"

int main() {
    const auto dir = std::filesystem::temp_directory_path() / L"metro11-files-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / L"a.txt";

    CHECK(!ReadWholeFile(file).has_value());
    CHECK(WriteFileAtomic(file, "one\n"));
    CHECK(ReadWholeFile(file) == "one\n");
    CHECK(WriteFileAtomic(file, "two"));   // replaces the old content
    CHECK(ReadWholeFile(file) == "two");
    CHECK(!std::filesystem::exists(dir / L"a.txt.tmp"));
    CHECK(!WriteFileAtomic(dir / L"no-such-dir" / L"b.txt", "x"));

    CHECK(DataDir().filename() == L"metro11");
    CHECK(std::filesystem::is_directory(DataDir()));
    CHECK(ExePath().ends_with(L"files_test.exe"));
    std::filesystem::remove_all(dir);
}
