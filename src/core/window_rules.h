#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// What forced maximize needs to know about a top-level window (gathered in src/app/maximizer.cpp).
struct WindowFacts {
    bool visible = true, cloaked = false;
    bool child = false, owned = false, toolWindow = false;
    bool sizable = true, maximizeBox = true;   // WS_THICKFRAME, WS_MAXIMIZEBOX
    bool minimized = false, maximized = false;
    bool arranged = false;                     // snapped by Windows (IsWindowArranged)
    bool coversMonitor = false;                // full screen, e.g. a browser after F11
    bool ours = false;
    bool fileDialog = false;                   // the shell's Open/Save or folder picker: a #32770 dialog hosting SHELLDLL_DefView
    std::wstring className, exe;               // exe: the file name, e.g. L"notepad.exe"
};

bool IsExcluded(const std::wstring& exe, const std::vector<std::wstring>& exclusions);   // exe names, any case

// Spec 9.8: only resizable main windows are managed: top-level, visible, unowned, not a tool window,
// resizable with a maximize box, not cloaked, not ours, not shell UI. The one dialog that is managed is the
// shell's file or folder picker (owned, but resizable). `exclusions` are exe names, any case.
bool IsManaged(const WindowFacts& w, const std::vector<std::wstring>& exclusions);
// A managed window shown normally: not minimized, maximized, snapped or full screen.
bool NeedsMaximize(const WindowFacts& w, const std::vector<std::wstring>& exclusions);

// Never fight an app: a window that undoes our maximize 3 times within 5 s is given up on until it closes.
class FightGuard {
public:
    bool Allow(uintptr_t window, uint64_t nowMs);   // true, and counted, if we may maximize it now
    void Forget(uintptr_t window);                  // the window closed

private:
    std::unordered_map<uintptr_t, std::vector<uint64_t>> attempts_;
    std::unordered_set<uintptr_t> gaveUp_;
};
