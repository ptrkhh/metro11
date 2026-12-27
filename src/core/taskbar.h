#pragma once
#include <windows.h>

// Explorer's own taskbars. Nothing here waits on Explorer.
inline constexpr wchar_t kIconsWindowName[] = L"metro11 icons";   // the title of our own window of that class (tray_host.cpp): never found here
HWND FindTaskbar();             // the primary display's; null: Explorer isn't running, or isn't ready
void ShowTaskbars(bool show);   // all displays'
