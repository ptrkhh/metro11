#pragma once
#include <windows.h>

inline constexpr UINT kLayoutFileMessage = WM_APP + 9;   // a file dialog is done: call OnLayoutFile()

// The Start layout to a file of the user's choice, and back (spec 9.1). UI thread only, while the mode is on.
// Windows' file dialog runs on a thread of its own, which also reads or writes the file and then posts
// kLayoutFileMessage to `notify`. One at a time: while one is open, both only bring it forward.
// For the rest of metro11 the dialog is another app's window (see ui::IsOurs).
bool ExportLayout(HWND notify);   // the layout as it is now, also if it changes under the dialog. False: it has no tiles
void ImportLayout(HWND notify);
// Applies what an import read. Returns the text of a notice for the user, or null.
const wchar_t* OnLayoutFile(bool modeOn);
