#pragma once
#include <windows.h>

// Explorer's own taskbars. Nothing here waits on Explorer.
inline constexpr wchar_t kIconsWindowName[] = L"metro11 icons";   // the title of our own window of that class (tray_host.cpp): never found here
HWND FindTaskbar();             // the primary display's; null: Explorer isn't running, or isn't ready
bool TaskbarHidden();           // it is there, but hidden with ShowTaskbars. One that hides itself (auto-hide) isn't
// All displays'. Explorer does it when it gets to it, and until then they look as before. So where a hide may still be on its way,
// a show goes out even if they look shown (afterHide): else the hide would come last.
void ShowTaskbars(bool show, bool afterHide);
