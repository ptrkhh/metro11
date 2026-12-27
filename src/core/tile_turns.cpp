#include "tile_turns.h"
#include <algorithm>
#include <map>
#include <utility>

std::vector<Note> OnFace(const std::vector<Note>& notes, const Turns& turns) {
    if (!turns.face) return {};
    const size_t from = std::min((turns.face - 1) * turns.each, notes.size()), to = std::min(from + turns.each, notes.size());
    return {notes.begin() + ptrdiff_t(from), notes.begin() + ptrdiff_t(to)};
}

News WhatIsNew(const std::vector<Note>& was, const std::vector<Note>& now, int64_t since) {
    News news;
    for (const Note& n : now) {
        if (std::ranges::find(was, n.id, &Note::id) != was.end()) continue;
        ++news.added;
        news.seen |= n.arrived > since;
    }
    return news;
}

bool TileTurns::Changed(size_t notes, const News& what, unsigned beat) {
    turns.Changed(notes);
    news = notes && (news || what.added);
    if (!what.seen) return false;
    moment = beat % kFaceBeats;
    return true;
}

void TileTurns::Next(size_t notes) {
    if (std::exchange(news, false)) turns.Arrived(1);
    else turns.Next(notes);
}

void TileTurns::Newest(size_t notes) {
    news = false;
    turns.face = notes ? 1 : 0;
}

void TileTurns::Resize(int each) {
    if (turns.face) turns.face = (turns.face - 1) * turns.each / each + 1;
    turns.each = each;
}

unsigned FirstMoment(size_t n) { return unsigned(n * 2 + n / 3 % 2) % kFaceBeats; }

std::vector<std::vector<Note>> NotesByTile(const std::vector<Note>& all, const std::vector<TileName>& tiles) {
    // Each sender is asked about once for each tile: there can be 1000 notifications and 200 tiles, but the senders are few.
    std::map<std::wstring_view, size_t> numbers;
    std::vector<const Note*> senders;   // one of each one's
    std::vector<size_t> from;           // by notification: its sender
    for (const Note& n : all) {
        const auto [sender, first] = numbers.try_emplace(n.app, senders.size());
        if (first) senders.push_back(&n);
        from.push_back(sender->second);
    }
    std::vector<std::vector<Note>> by(tiles.size());
    for (size_t t = 0; t < tiles.size(); ++t) {
        if (tiles[t].app.empty()) continue;
        std::vector<char> its;
        for (const Note* s : senders) its.push_back(BelongsTo(*s, tiles[t].app, tiles[t].name));
        if (std::ranges::find(its, char(true)) == its.end()) continue;
        for (size_t n = 0; n < all.size(); ++n)
            if (its[from[n]]) by[t].push_back(all[n]);
    }
    return by;
}
