#include "tile_turns.h"
#include "check.h"

namespace {
std::vector<Note> Notes(std::initializer_list<uint32_t> ids, int64_t arrived = 100) {
    std::vector<Note> notes;
    for (const uint32_t id : ids) notes.push_back({.id = id, .app = L"a", .header = L"x", .arrived = arrived});
    return notes;
}

void TurnsTest() {
    Turns t;
    CHECK(t.Faces(0) == 1 && t.Faces(20) == 21 && (Turns{.each = 3}.Faces(20) == 8));
    t.Next(2); CHECK(t.face == 1);
    t.Next(2); t.Next(2); CHECK(t.face == 0);
    t.Next(0); CHECK(t.face == 0);
    t.face = 5; t.Arrived(1); CHECK(t.face == 1);
    t.face = 5; t.Changed(3); CHECK(t.face == 0);
    t.face = 2; t.Changed(3); CHECK(t.face == 2);
    t.Arrived(0); CHECK(t.face == 2);   // nothing new: it stays
}

void OnFaceTest() {
    const std::vector<Note> notes = Notes({9, 8, 7, 6});
    CHECK(OnFace(notes, {}).empty() && OnFace(notes, {.face = 2}) == Notes({8}) && OnFace({}, {.face = 1}).empty());
    CHECK(OnFace(notes, {.each = 3, .face = 1}) == Notes({9, 8, 7}) && OnFace(notes, {.each = 3, .face = 2}) == Notes({6}));
    CHECK(OnFace(notes, {.face = 5}).empty());
}

void MomentsTest() {
    TileTurns t{.moment = 2};
    CHECK(!t.Due(1) && t.Due(2) && !t.Due(3) && !t.Due(7) && t.Due(8));   // every 6 beats
    unsigned moments = 0;
    for (size_t n = 0; n < kFaceBeats; ++n) moments |= 1u << FirstMoment(n);
    CHECK(moments == 0x3F && FirstMoment(6) == FirstMoment(0));   // six tiles: each has its own
}

void NewsTest() {
    CHECK(WhatIsNew({}, Notes({1, 2}), 100) == (News{2, false}));   // arrived before Start was seen, or as it opened
    CHECK(WhatIsNew(Notes({1}), Notes({2, 1}, 101), 100) == (News{1, true}));
    CHECK(WhatIsNew(Notes({3, 2, 1}), Notes({2}, 101), 100) == News{});   // some went; what stays isn't new
    std::vector<Note> both = Notes({5}, 101);
    both.push_back(Notes({4})[0]);
    CHECK(WhatIsNew({}, both, 100) == (News{2, true}));
    std::vector<Note> changed = Notes({1}, 101);
    changed[0].text = L"60%";
    CHECK(WhatIsNew(Notes({1}, 101), changed, 100) == News{});   // the same one says something else: a progress, say
}

void TileTurnsTest() {
    // New since the last time: the newest is the next face, at the tile's own moment; then they go on from there.
    TileTurns t{.turns = {.face = 3}, .moment = 2};
    CHECK(!t.Changed(6, {2, false}) && t.turns.face == 3);
    t.Next(6, 8); CHECK(t.turns.face == 1 && t.moment == 2);
    t.Next(6, 14); CHECK(t.turns.face == 2 && t.moment == 2);
    // New while Start is seen: at once, and the next face 6 beats later.
    CHECK(t.Changed(7, {1, true}));
    t.Next(7, 15); CHECK(t.turns.face == 1 && t.moment == 3 && !t.Due(16) && !t.Due(20) && t.Due(21));
    // It had to wait, for a finger: the 6 beats begin once it is there.
    CHECK(t.Changed(8, {1, true}) && t.moment == 3);
    t.Next(8, 20); CHECK(t.turns.face == 1 && !t.Due(21) && !t.Due(25) && t.Due(26));
    // It couldn't move then: still the next face, also if another one goes meanwhile.
    t.turns.face = 4;
    CHECK(t.Changed(9, {1, true}) && !t.Changed(8, {}));
    t.Next(8, 26); CHECK(t.turns.face == 1);
    // All gone: the icon is next, and nothing is news any more.
    t.turns.face = 1;
    CHECK(!t.Changed(8, {1, false}) && !t.Changed(0, {}));
    t.Next(0, 32); CHECK(t.turns.face == 0);
    t.Changed(2, {}); t.turns.face = 1; t.Next(2, 38); CHECK(t.turns.face == 2);
    // "Animation effects" off.
    t.Changed(3, {1, false}); t.Newest(3); CHECK(t.turns.face == 1);
    t.Next(3, 44); CHECK(t.turns.face == 2);   // on again: it was seen
    t.Newest(0); CHECK(t.turns.face == 0);
    // Another size: the face that has the first of those it showed.
    t.turns.face = 5; t.Resize(3); CHECK(t.turns.each == 3 && t.turns.face == 2);
    t.Resize(1); CHECK(t.turns.each == 1 && t.turns.face == 4);
    t.turns.face = 0; t.Resize(3); CHECK(t.turns.face == 0);
}

void NotesByTileTest() {
    std::vector<Note> all = Notes({5, 4, 3, 2, 1});
    all[1].app = all[3].app = L"b";
    all[1].appName = all[3].appName = L"Bee";
    all[2].app = L"c";   // nobody's
    const auto by = NotesByTile(all, {{L"A", L""}, {L"D:\\x\\b.exe", L"bee"}, {}, {L"a", L"Other"}, {L"z", L"Zed"}});
    CHECK(by.size() == 5 && by[0].size() == 2 && by[0][0].id == 5 && by[0][1].id == 1);   // newest first
    CHECK(by[1].size() == 2 && by[1][0].id == 4 && by[1][1].id == 2);
    CHECK(by[2].empty() && by[3] == by[0] && by[4].empty());   // a tile that shows none; two of one app show the same
    CHECK(NotesByTile({Note{.header = L"x"}}, {{}})[0].empty() && NotesByTile(all, {}).empty());
}
}   // namespace

int main() {
    TurnsTest();
    OnFaceTest();
    MomentsTest();
    NewsTest();
    TileTurnsTest();
    NotesByTileTest();
}
