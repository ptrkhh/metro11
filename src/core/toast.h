#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

// What a notification says, and whose tile it is for. All of it is untrusted: it is from other programs and websites.
struct Note {
    uint32_t id = 0;              // Windows' id: RemoveNotification takes it
    std::wstring app;             // the sender's AppUserModelId
    std::wstring appName;         // its display name; empty: unknown, or the Apps folder has the sender itself, so only its id counts
    std::wstring webApp;          // the sender is Edge, for an installed web app: that app's id. Else empty
    std::wstring header, text;    // the first line; the others, one space between them and for each line break. Never logged
    int64_t arrived = 0;          // Unix time
    enum class Opens { App, Address, Activator } opens = Opens::App;
    std::wstring launch;          // Address: the address. Activator: the arguments; can be empty
    bool operator==(const Note&) const = default;
};
using NoteData = std::map<std::wstring, std::wstring>;   // NotificationData's: a text that is just {key} has that value
// header, text, opens and launch; the rest is the caller's. Header and text have at most 200 characters each.
std::optional<Note> ParseToast(std::wstring_view xml, const NoteData& data = {});   // none: no XML, no toast, or it says nothing
int64_t UnixOfFileTime(int64_t fileTime);
// What follows Edge's id in a sender's: an installed web app's start address, "<code> <address>" for a website in a tab, or "App".
std::wstring_view EdgeAddress(std::wstring_view sender);   // empty: it isn't Edge
// Whose notification: the tile's id is the sender's. An installed web app's: that app's tile. The rest of Edge's, its own and its
// websites': Edge's tile. Else the display names are the same.
bool BelongsTo(const Note& note, std::wstring_view tileApp, std::wstring_view tileName);
