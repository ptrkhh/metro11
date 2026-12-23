#pragma once
#include <string>

// Which apps are new: installed since metro11 first looked, and not opened from it yet (seen_apps.h; apps.json in the
// data folder). While apps.json can't be read nothing is new, until the next start. UI thread only.
void SeeAppList();   // takes in Apps(). Only a complete list (kAppsMessage): an app without a date counts as known for good
bool IsNewApp(const std::wstring& id);
int NewAppCount();   // of the apps installed now
void NoteAppOpened(const std::wstring& id);   // it isn't new any more
