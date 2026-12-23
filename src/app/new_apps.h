#pragma once
#include <string>

// Which apps are new: installed since metro11 first looked, and not opened from it yet (seen_apps.h; apps.json in the
// data folder). While apps.json can't be read nothing is new, until the next start. UI thread only.

// Takes in Apps(), once a list with its dates has come (kAppsMessage, wParam 1): the first one ever makes every app known.
// It can be a newer refresh's first list by then: an app that has no date there yet is decided at a later look.
void SeeAppList();
bool IsNewApp(const std::wstring& id);
int NewAppCount();   // of the apps installed now
void NoteAppOpened(const std::wstring& id);   // it isn't new any more
