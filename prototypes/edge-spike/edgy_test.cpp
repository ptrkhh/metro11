#include "check.h"
#include "edgy.h"
#include <windows.h>

static const std::wstring kTestKey = L"Software\\metro11-test\\Wisp\\Touch";

int main() {
    const auto bk = std::filesystem::temp_directory_path() / "metro11-edgy-test.txt";
    auto clean = [&] {
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\metro11-test");
        std::filesystem::remove(bk);
    };
    clean();

    // backup text round trip
    CHECK(FormatBackup({0u, std::nullopt}) == "left=0\nright=absent\n");
    CHECK(ParseBackup("left=0\nright=absent\n") == EdgySettings{0u, std::nullopt});
    CHECK(!ParseBackup("nonsense").has_value());

    // turn off, then restore the original values   [Review Focus 2: --restore uses this path]
    WriteEdgy(kTestKey, {1u, std::nullopt});
    TurnOffWindowsSwipes(kTestKey, bk);
    CHECK(ReadEdgy(kTestKey) == EdgySettings{0u, 0u});
    CHECK(RestoreWindowsSwipes(kTestKey, bk));
    CHECK(ReadEdgy(kTestKey) == EdgySettings{1u, std::nullopt});
    CHECK(!std::filesystem::exists(bk));

    // a second turn-off (second instance) keeps the first backup   [Review Focus 1]
    WriteEdgy(kTestKey, {1u, 1u});
    TurnOffWindowsSwipes(kTestKey, bk);
    TurnOffWindowsSwipes(kTestKey, bk);
    CHECK(RestoreWindowsSwipes(kTestKey, bk));
    CHECK(ReadEdgy(kTestKey) == EdgySettings{1u, 1u});

    // restore without a backup changes nothing
    WriteEdgy(kTestKey, {0u, 0u});
    CHECK(!RestoreWindowsSwipes(kTestKey, bk));
    CHECK(ReadEdgy(kTestKey) == EdgySettings{0u, 0u});

    clean();
}
