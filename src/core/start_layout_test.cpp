#include "start_layout.h"
#include <windows.h>
#include "check.h"
#include "files.h"

namespace {
const wchar_t* Id(const StartLayout& l, size_t i) { return l.groups[0].tiles[i].app.c_str(); }
}

int main() {
    // round trips, with a live-tile plugin's data kept as it was [U seam]
    StartLayout two;
    two.groups.push_back({L"Work", {{L"MSEdge", TileSize::Wide}, {kDesktopTile, TileSize::Medium}}});
    two.groups.push_back({L"", {{L"Microsoft.WindowsTerminal_8wekyb3d8bbwe!App", TileSize::Small}, {L"x", TileSize::Large}}});
    CHECK(LayoutFromJson(LayoutToJson(two)) == two);
    // a tile's new-window switch: written only when on, and only a boolean counts
    StartLayout own;
    own.groups.push_back({L"", {{L"a"}}});
    CHECK(LayoutToJson(own).find("newWindow") == std::string::npos);
    own.groups[0].tiles[0].newWindow = true;
    CHECK(LayoutFromJson(LayoutToJson(own)) == own);
    const auto yes = LayoutFromJson("{\"groups\":[{\"tiles\":[{\"app\":\"a\",\"newWindow\":\"yes\"}]}]}");
    CHECK(yes && !yes->groups[0].tiles[0].newWindow);
    const auto once = LayoutFromJson(
        "\xEF\xBB\xBF{\"version\":1,\"groups\":[{\"name\":\"\",\"tiles\":[{\"app\":\"a\",\"size\":\"small\"},"
        "{\"app\":\"b\",\"size\":\"huge\",\"live\":{\"kind\":\"weather\",\"city\":\"Bandung\"}},{\"size\":\"wide\"}]},7]}");
    CHECK(once.has_value());
    CHECK(once->groups.size() == 1);                        // a group that isn't an object is skipped
    CHECK(once->groups[0].tiles.size() == 2);               // so is a tile without an app
    CHECK(once->groups[0].tiles[0].size == TileSize::Small);
    CHECK(once->groups[0].tiles[1].size == TileSize::Medium);   // an unknown size is medium
    CHECK(once->groups[0].tiles[1].live.find(L"Bandung") != std::wstring::npos);
    CHECK(LayoutFromJson(LayoutToJson(*once)) == once);
    CHECK(LayoutFromJson("{}") == StartLayout{});
    CHECK(!LayoutFromJson("not json").has_value());
    CHECK(!LayoutFromJson("{\"groups\":3}").has_value());
    CHECK(LayoutPath() == DataDir() / L"start.json");

    // the first run pins whichever of Windows' usual apps exist (spec 9.5), by ID, else by name, then Desktop
    const StartLayout first = FirstRunLayout({
        {L"Microsoft.WindowsTerminal_8wekyb3d8bbwe!App", L"Terminal"},
        {L"MSEdge", L"Microsoft Edge"},
        {L"Microsoft.OneDrive.Photos_8wekyb3d8bbwe!OneDrive.App", L"Photos"},
        {L"outlook.live.com-E069DD9B_ad12m90dr0gt2!App", L"Outlook (PWA)"},
        {L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel", L"Settings"},
        {L"Microsoft.Office.WINWORD.EXE.15", L"Word"},
    });
    CHECK(first.groups.size() == 1);
    CHECK(first.groups[0].tiles.size() == 6);
    CHECK(std::wstring(Id(first, 0)) == L"MSEdge" && first.groups[0].tiles[0].size == TileSize::Wide);
    CHECK(std::wstring(Id(first, 1)) == L"windows.immersivecontrolpanel_cw5n1h2txyewy!microsoft.windows.immersivecontrolpanel");
    CHECK(std::wstring(Id(first, 2)) == L"Microsoft.OneDrive.Photos_8wekyb3d8bbwe!OneDrive.App");
    CHECK(first.groups[0].tiles[2].size == TileSize::Wide);
    CHECK(std::wstring(Id(first, 3)) == L"outlook.live.com-E069DD9B_ad12m90dr0gt2!App");   // "Outlook (...)"
    CHECK(std::wstring(Id(first, 4)) == L"Microsoft.WindowsTerminal_8wekyb3d8bbwe!App");
    CHECK(std::wstring(Id(first, 5)) == kDesktopTile && first.groups[0].tiles[5].size == TileSize::Wide);
    CHECK(FirstRunLayout({}).groups[0].tiles.size() == 1);   // just Desktop

    // the file: missing, good, broken (set aside as .bad)
    const auto dir = std::filesystem::temp_directory_path() / L"metro11-layout-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / L"start.json";
    CHECK(!LoadLayout(file).existed);
    CHECK(SaveLayout(file, two));
    const LoadedLayout good = LoadLayout(file);
    CHECK(good.existed && !good.broken && good.layout == two);
    CHECK(WriteFileAtomic(file, "{broken"));
    const LoadedLayout broken = LoadLayout(file);
    CHECK(broken.existed && broken.broken && broken.layout == StartLayout{});
    CHECK(std::filesystem::exists(dir / L"start.json.bad"));

    // the file while another program holds it: `share` is what that program lets others do with it
    const auto loadHeld = [&](DWORD share) {
        const HANDLE h = CreateFileW(file.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        CHECK(h != INVALID_HANDLE_VALUE);
        const LoadedLayout l = LoadLayout(file);
        CloseHandle(h);
        return l;
    };
    CHECK(SaveLayout(file, two));
    const LoadedLayout locked = loadHeld(0);   // can't be read
    CHECK(locked.existed && locked.unreadable && !locked.broken);
    CHECK(LoadLayout(file).layout == two);     // still there, untouched
    CHECK(WriteFileAtomic(file, "{broken"));
    const LoadedLayout stuck = loadHeld(FILE_SHARE_READ);   // broken, and can't be set aside: the only copy
    CHECK(stuck.existed && stuck.broken && stuck.unreadable);
    CHECK(ReadWholeFile(file) == "{broken");
    std::filesystem::remove_all(dir);
}
