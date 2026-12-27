#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include "toast.h"

// The notifications in Windows' Notification Center, for Start's tiles (spec 9.5). They are read from Windows' own database,
// read-only and only while Start watches them, if Windows' privacy setting lets us; removed and opened as Windows does it. If the
// database can't be read, there are none, and the log says so once. What one says or opens is never logged.
// All below: UI thread only, which never waits here.
inline constexpr UINT kNotesMessage = WM_APP + 14;   // NotesNow() has changed; never a second one before NotesNow
void WatchNotes(HWND app, bool on);                  // on: a look at once, then every second. Off: nothing, NotesNow() stays
std::vector<Note> NotesNow();                        // newest first
void RemoveNotes(std::vector<uint32_t> ids);         // from Windows' list too; gone from NotesNow() at once
// Not for Opens::App. As OpenBehindFlip's `open`: if it can't be opened, or its app doesn't answer for 5 s, `tileApp` starts, as by
// ShellOpen; not if it has come up by itself by then, as from the tray. Is `tileApp` open already and doesn't answer for 0.5 s, its
// window comes forward instead, as by a tap on its tile. An address always has the 5 s, and then `tileApp` starts. If the window or
// the start fails too, `splash` gets kLaunchFailedMessage.
void OpenNote(Note note, std::wstring tileApp, HWND splash, WPARAM launch);
