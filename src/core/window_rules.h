#pragma once
#include <windows.h>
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
    bool minimized = false, maximized = false; // maximized: and at full size
    SIZE shrunk{};                             // has the maximized style, but its app made it only this big; else 0 x 0
    bool arranged = false;                     // snapped by Windows (IsWindowArranged)
    bool coversMonitor = false;                // full screen, e.g. a browser after F11
    bool ours = false;
    bool fileDialog = false;                   // the shell's Open/Save or folder picker: a #32770 dialog hosting SHELLDLL_DefView
    std::wstring className, exe;               // exe: the file name, e.g. L"notepad.exe"
};

// As big as the work area. A maximized window overhangs it by its frame; some apps maximize to exactly the work area, or leave
// a line for a hidden taskbar: a few pixels less is full size too. Not where it is: Windows may slide it up for the touch
// keyboard.
bool IsFullSize(const RECT& window, const RECT& work);

// More than half of `window` lies under these, together. Two apps side by side can overlap, if one has a least width that is
// more than half of the screen, and both are still in sight.
bool IsCovered(const RECT& window, const std::vector<RECT>& above);

bool IsExcluded(const std::wstring& exe, const std::vector<std::wstring>& exclusions);   // exe names, any case

// Spec 9.8: only resizable main windows are managed: top-level, visible, unowned, not a tool window,
// resizable with a maximize box, not cloaked, not ours, not shell UI. The one dialog that is managed is the
// shell's file or folder picker (owned, but resizable). `exclusions` are exe names, any case.
bool IsManaged(const WindowFacts& w, const std::vector<std::wstring>& exclusions);
// A managed window shown normally: not minimized, maximized, snapped or full screen.
bool NeedsMaximize(const WindowFacts& w, const std::vector<std::wstring>& exclusions);

enum class MaximizeStep { Leave, LookLater, Maximize, GiveUp };   // GiveUp: once, then Leave

// Never fight an app: a window that undoes our maximize 3 times within 5 s is given up on until it closes.
class FightGuard {
public:
    // What to do now about a window that NeedsMaximize. LookLater: look again soon, until the answer is another one.
    // - Our maximize lands asynchronously: for 1 s after an attempt nobody can tell its echo from the app fighting back.
    // - A shrunk window gets 1 s too: after a rotation, or when the taskbar hides, Windows resizes the maximized ones itself.
    //   And as it is restored first, which shows, it has 3 attempts of its own within 60 s, however slowly its app shrinks it.
    //   After those it is left, as is one that comes out of an attempt as big as it went in: that is its full size
    //   (WM_GETMINMAXINFO). That holds until it closes, but only while it is shrunk: once restored, it is maximized as any
    //   window.
    MaximizeStep Look(uintptr_t window, uint64_t nowMs, SIZE shrunk);
    void Full(uintptr_t window);                    // it was seen maximized, at full size
    bool GaveUp(uintptr_t window, SIZE shrunk) const;   // so Look says Leave
    bool Allow(uintptr_t window, uint64_t nowMs);   // true, and counted, if we may maximize it now, not being shrunk
    void Forget(uintptr_t window);                  // the window closed

private:
    struct Memory {
        uint64_t waitUntil = 0;
        bool shrunk = false;   // at the last look
        bool left = false;     // given up on while it is shrunk
        std::vector<uint64_t> tries;   // our attempts on it while shrunk, of the last 60 s
        SIZE before{};         // its size before our last attempt, if it was shrunk and hasn't been full since
    };
    std::unordered_map<uintptr_t, Memory> windows_;
    std::unordered_map<uintptr_t, std::vector<uint64_t>> attempts_;
    std::unordered_set<uintptr_t> gaveUp_;
};
