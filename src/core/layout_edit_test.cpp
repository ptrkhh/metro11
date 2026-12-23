#include "layout_edit.h"
#include "check.h"

namespace {
StartLayout Two() {   // A: a b c; B: d
    StartLayout l;
    l.groups.push_back({L"A", {{L"a"}, {L"b"}, {L"c"}}});
    l.groups.push_back({L"B", {{L"d"}}});
    return l;
}
std::wstring Text(const StartLayout& l) {   // "A:abc B:d"
    std::wstring s;
    for (const TileGroup& g : l.groups) {
        if (!s.empty()) s += L' ';
        s += g.name + L":";
        for (const Tile& t : g.tiles) s += t.app;
    }
    return s;
}
bool At(TileRef r, size_t group, size_t tile) { return r.group == group && r.tile == tile; }
}   // namespace

int main() {
    StartLayout l = Two();
    CHECK(At(MoveTile(l, {0, 0}, {0, 2}), 0, 1) && Text(l) == L"A:bac B:d");
    l = Two();
    CHECK(At(MoveTile(l, {0, 0}, {0, 3}), 0, 2) && Text(l) == L"A:bca B:d");
    l = Two();
    CHECK(At(MoveTile(l, {0, 1}, {0, 1}), 0, 1) && Text(l) == L"A:abc B:d");   // its own place
    l = Two();
    CHECK(At(MoveTile(l, {0, 1}, {1, 0}), 1, 0) && Text(l) == L"A:ac B:bd");
    l = Two();
    CHECK(At(MoveTile(l, {1, 0}, {0, 0}), 0, 0) && Text(l) == L"A:dabc");      // the emptied group goes
    l = Two();
    MoveGroup(l, 1, 0);
    CHECK(Text(l) == L"B:d A:abc");
    CHECK(At(MoveTile(l, {0, 0}, {1, 3}), 0, 3) && Text(l) == L"A:abcd");      // ... and the later ones move up

    l = Two();
    CHECK(At(MoveTileToNewGroup(l, {0, 1}, 1), 1, 0) && Text(l) == L"A:ac :b B:d");
    l = Two();
    CHECK(At(MoveTileToNewGroup(l, {0, 1}, 2), 2, 0) && Text(l) == L"A:ac B:d :b");
    l = Two();
    CHECK(At(MoveTileToNewGroup(l, {1, 0}, 0), 0, 0) && Text(l) == L":d A:abc");
    l = Two();
    CHECK(At(MoveTileToNewGroup(l, {1, 0}, 1), 1, 0) && Text(l) == L"A:abc B:d");   // alone, dropped beside itself
    CHECK(At(MoveTileToNewGroup(l, {1, 0}, 2), 1, 0) && Text(l) == L"A:abc B:d");

    l = Two();
    UnpinTile(l, {0, 1});
    CHECK(Text(l) == L"A:ac B:d");
    UnpinTile(l, {1, 0});
    CHECK(Text(l) == L"A:ac");
    ResizeTile(l, {0, 1}, TileSize::Large);
    CHECK(l.groups[0].tiles[1].size == TileSize::Large);
    RenameGroup(l, 0, L"  Work \t");
    CHECK(l.groups[0].name == L"Work");
    RenameGroup(l, 0, std::wstring(100, L'x'));
    CHECK(l.groups[0].name.size() == 64);
    const std::wstring smile = L"\xD83D\xDE00", x63(63, L'x');   // one character of two units
    RenameGroup(l, 0, x63 + smile);
    CHECK(l.groups[0].name == x63);                                // the 64th unit is its first half: it goes whole
    RenameGroup(l, 0, x63.substr(1) + smile + L"y");
    CHECK(l.groups[0].name == x63.substr(1) + smile);              // just fits
    RenameGroup(l, 0, x63 + smile[0]);
    CHECK(l.groups[0].name == x63);                                // cut there already, by the text field

    l = Two();
    l.groups.push_back({L"C", {{L"e"}}});
    MoveGroup(l, 0, 2);
    CHECK(Text(l) == L"B:d A:abc C:e");   // backwards, to between two
    MoveGroup(l, 0, 3);
    CHECK(Text(l) == L"A:abc C:e B:d");   // ... and to the end
    MoveGroup(l, 1, 1);
    MoveGroup(l, 1, 2);
    CHECK(Text(l) == L"A:abc C:e B:d");   // its own place, by either number

    const StartLayout before = l;   // what isn't there changes nothing
    UnpinTile(l, {5, 0});
    ResizeTile(l, {0, 9}, TileSize::Small);
    MoveTile(l, {0, 0}, {7, 0});
    MoveTile(l, {3, 0}, {0, 0});
    MoveTileToNewGroup(l, {0, 9}, 0);
    MoveGroup(l, 4, 0);
    MoveGroup(l, 0, 4);
    RenameGroup(l, 4, L"no");
    CHECK(l == before);

    StartLayout pins;
    CHECK(PinApp(pins, L"a") && pins.groups.size() == 1 && pins.groups[0].tiles[0].size == TileSize::Medium);
    CHECK(PinApp(pins, L"b") && pins.groups[0].tiles.size() == 2);          // the last group has no name: into it
    CHECK(!PinApp(pins, L"A") && IsPinned(pins, L"B") && !IsPinned(pins, L"c"));
    pins.groups[0].name = L"Work";
    CHECK(PinApp(pins, L"c") && pins.groups.size() == 2 && pins.groups[1].tiles[0].app == L"c" && pins.groups[1].name.empty());
    pins.groups[0].tiles.push_back({L"c"});                                 // a second tile of the same app, by hand
    UnpinApp(pins, L"C");
    CHECK(pins.groups.size() == 1 && pins.groups[0].tiles.size() == 2 && !IsPinned(pins, L"c"));
    UnpinApp(pins, L"gone");
    CHECK(pins.groups[0].tiles.size() == 2);
    StartLayout kept{{{L"Empty", {}}, {L"", {{L"a"}, {L"b", TileSize::Wide, L"{\"n\":1}", true}}}, {L"Gone", {{L"A"}, {L"a"}}}}};
    UnpinApp(kept, L"a");   // only the group this emptied goes; the tile that stays is untouched
    CHECK(kept == (StartLayout{{{L"Empty", {}}, {L"", {{L"b", TileSize::Wide, L"{\"n\":1}", true}}}}}));
    StartLayout own{{{L"", {{L"a"}, {L"b"}, {L"a"}}}}};
    UnpinApp(own, own.groups[0].tiles[0].app);   // the layout's own string, which the removal overwrites
    CHECK(Text(own) == L":b");
    StartLayout full{{{L"", std::vector<Tile>(kMaxTiles, Tile{L"x"})}}};
    CHECK(!PinApp(full, L"y") && full.groups[0].tiles.size() == kMaxTiles);
}
