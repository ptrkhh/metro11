#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>
#include "toast.h"

// What a tile with notifications shows in turn. Faces: 0 is the icon; then the notifications, newest first, `each` on a face.
struct Turns {
    int each = 1;            // a large tile's is 3
    size_t face = 0;
    size_t Faces(size_t notes) const { return 1 + (notes + each - 1) / each; }   // small tiles aren't asked
    void Next(size_t notes) { face = (face + 1) % Faces(notes); }                // from the last back to the icon
    void Arrived(size_t added) {   // new ones at the front: the first face with a notification
        if (added) face = 1;
    }
    void Changed(size_t notes) {   // some went: the same face, or the icon if there is none
        if (face >= Faces(notes)) face = 0;
    }
};
std::vector<Note> OnFace(const std::vector<Note>& notes, const Turns& turns);   // those the face shows; none: the icon

// What came to a tile's notifications: so many, and whether one of them came after `since` (Unix time), while Start was seen.
struct News {
    size_t added = 0;
    bool seen = false;
    bool operator==(const News&) const = default;
};
News WhatIsNew(const std::vector<Note>& was, const std::vector<Note>& now, int64_t since);

// A tile's turns as time passes, in beats: one each second while Start is seen.
inline constexpr unsigned kFaceBeats = 6;   // a face stays 6 seconds [U]
struct TileTurns {
    Turns turns;
    unsigned moment = 0;     // the beat of every kFaceBeats at which it moves on
    bool news = false;       // the newest notification hasn't been a face yet, so it is the next one
    bool Due(unsigned beat) const { return beat % kFaceBeats == moment; }
    bool Changed(size_t notes, const News& what);   // there are `notes` now. True: it moves on at once, for what came while Start was seen
    void Next(size_t notes, unsigned beat);         // it moves on now, and its turns go on from there
    void Newest(size_t notes);   // with Windows' "Animation effects" off: it stays there
    void Resize(int each);       // the face that has the first of what it showed
};
unsigned FirstMoment(size_t n);   // of the n-th tile that begins: neighbours don't move one right after the other

struct TileName {
    std::wstring_view app, name;   // as BelongsTo's; no `app`: it shows none
};
// Each tile's notifications, in the order of `all`.
std::vector<std::vector<Note>> NotesByTile(const std::vector<Note>& all, const std::vector<TileName>& tiles);
