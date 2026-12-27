#pragma once
#include <cstddef>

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
