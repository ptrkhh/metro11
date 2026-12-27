#include "start_layout.h"
#include <windows.h>
#include "check.h"
#include "denied.h"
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
    // "liveOff" the same way, and "live" beside it stays as it is
    StartLayout quiet;
    quiet.groups.push_back({L"", {{L"a"}}});
    CHECK(LayoutToJson(quiet).find("liveOff") == std::string::npos);
    quiet.groups[0].tiles[0].liveOff = true;
    quiet.groups[0].tiles[0].live = L"{\"kind\":\"weather\"}";
    CHECK(LayoutToJson(quiet).find("\"liveOff\":true") != std::string::npos);
    CHECK(LayoutFromJson(LayoutToJson(quiet)) == quiet);
    const auto word = LayoutFromJson("{\"groups\":[{\"tiles\":[{\"app\":\"a\",\"liveOff\":\"yes\"}]}]}");
    CHECK(word && !word->groups[0].tiles[0].liveOff);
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
    CHECK(HasTiles(two) && !HasTiles({}));
    CHECK(!HasTiles(*LayoutFromJson("{\"groups\":[{\"name\":\"empty\"},{\"tiles\":[]}]}")));
    CHECK(HasTiles(*LayoutFromJson("{\"groups\":[{},{\"tiles\":[{\"app\":\"not installed\"}]}]}")));
    // more tiles than Start can draw, counted over all groups
    StartLayout many{{TileGroup{L"", std::vector<Tile>(kMaxTiles - 1)}, TileGroup{L"", std::vector<Tile>(1)}}};
    CHECK(kMaxTiles == 2000 && !TooManyTiles(many) && !TooManyTiles({}));
    many.groups[1].tiles.push_back({});
    CHECK(TooManyTiles(many));
    // nested deeper than Windows' parser goes, where it throws
    const std::string deep = std::string(100000, '[') + std::string(100000, ']');
    CHECK(!LayoutFromJson(deep) && !LayoutFromJson("{\"groups\":" + deep + "}"));
    CHECK(!LayoutFromJson("{\"groups\":[{\"tiles\":[{\"app\":\"a\",\"live\":" + deep + "}]}]}"));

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
    CHECK(!LoadLayout(dir / L"none" / L"start.json").existed);   // nor is there a folder yet
    CHECK(SaveLayout(file, two));
    const LoadedLayout good = LoadLayout(file);
    CHECK(good.existed && !good.broken && good.layout == two);
    CHECK(WriteFileAtomic(file, "{broken"));
    const LoadedLayout broken = LoadLayout(file);
    CHECK(broken.existed && broken.broken && broken.layout == StartLayout{});
    CHECK(std::filesystem::exists(dir / L"start.json.bad"));

    // the file while another program holds it: `share` is what that program lets others do with it
    const auto hold = [](const std::filesystem::path& p, DWORD share) {
        const HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        CHECK(h != INVALID_HANDLE_VALUE);
        return h;
    };
    const auto loadHeld = [&](DWORD share) {
        const HANDLE h = hold(file, share);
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
    // not even whether it is there can be told: that is no first run either
    CHECK(SaveLayout(file, two));
    const LoadedLayout denied = WhileDenied(file, [&] { return LoadLayout(file); });
    CHECK(denied.existed && denied.unreadable && !denied.broken);
    CHECK(LoadLayout(file).layout == two);

    // the backup before a save: one that is there already stays, or an import replaces it
    const auto backup = dir / L"start.json.bak";
    std::filesystem::remove(file);
    CHECK(BackUpLayout(file, false) && BackUpLayout(file, true));   // no file: nothing to lose
    CHECK(!std::filesystem::exists(backup));
    CHECK(SaveLayout(file, two));
    CHECK(BackUpLayout(file, false) && LoadLayout(backup).layout == two);   // the first copy
    CHECK(SaveLayout(file, own));
    CHECK(BackUpLayout(file, false) && LoadLayout(backup).layout == two);   // kept
    CHECK(BackUpLayout(file, true) && LoadLayout(backup).layout == own);    // replaced
    CHECK(SaveLayout(file, two));
    HANDLE held = hold(backup, FILE_SHARE_READ);
    CHECK(!BackUpLayout(file, true));    // it can't be replaced now
    CHECK(BackUpLayout(file, false));    // but it is there
    CloseHandle(held);
    CHECK(LoadLayout(backup).layout == own && LoadLayout(file).layout == two);   // both untouched
    std::filesystem::remove(file);
    CHECK(BackUpLayout(file, true) && LoadLayout(backup).layout == own);   // no file: the old backup stays
    std::filesystem::remove(backup);
    CHECK(SaveLayout(file, two));
    held = hold(file, 0);
    CHECK(!BackUpLayout(file, false) && !BackUpLayout(file, true));   // the file itself can't be read
    CloseHandle(held);
    CHECK(!std::filesystem::exists(backup));
    std::filesystem::remove_all(dir);
}
