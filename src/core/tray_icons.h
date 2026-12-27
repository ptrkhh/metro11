#pragma once
#include <windows.h>
#include <shellapi.h>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "pixels.h"

// The programs' icons, as they tell Explorer's taskbar of them, and what a click says back. All that comes in is
// untrusted: it is from other programs.
struct TrayIcon {
    uint32_t window = 0, id = 0, callback = 0, version = 0;   // window: a handle, as 32 bits; callback: the message it wants
    GUID guid{};                                              // zero: none
    std::wstring tip;
    bool hidden = false;                                      // by the program itself (NIS_HIDDEN)
    std::shared_ptr<const Pixels> picture;                    // null: none yet, or it couldn't be drawn
    bool Shown() const;   // not hidden, wants clicks, and isn't one of Explorer's own old three (GUIDs 7820ae73-, 74-, 75-: volume, network, power)
    bool operator==(const TrayIcon&) const = default;
};

class TrayIcons {
public:
    using Draw = std::function<std::shared_ptr<const Pixels>(uint32_t icon)>;   // the program's icon handle, only good now
    // What Shell_NotifyIcon sends: WM_COPYDATA with dwData 1. `explorer`: what Explorer answered; none: it didn't. Returns what to
    // answer the program: Explorer's answer (none: no), but yes to an added icon that Explorer says it has already. The list
    // follows the program either way.
    bool OnData(const void* data, size_t size, std::optional<bool> explorer, const Draw& draw);
    bool Drop(const std::function<bool(uint32_t window)>& alive);   // those whose window has gone. True: some
    const std::vector<TrayIcon>& All() const { return icons_; }     // in the order they came
    unsigned Changes() const { return changes_; }                   // goes up with every change that can be seen

private:
    std::vector<TrayIcon> icons_;
    unsigned changes_ = 0;
};

const TrayIcon* FindIcon(const std::vector<TrayIcon>& icons, uint32_t window, uint32_t id, const GUID& guid);   // by guid if that isn't zero

struct WhereQuestion { bool rightBottom = false; uint32_t window = 0, id = 0; GUID guid{}; };   // dwData 3: Shell_NotifyIconGetRect
std::optional<WhereQuestion> ParseWhere(const void* data, size_t size);

enum class IconClick { Tap, DoubleTap, Menu };
// What to post to the icon's window, as the message icon.callback, in this order. `at`: the icon's middle, on the screen.
std::vector<std::pair<WPARAM, LPARAM>> ClickMessages(const TrayIcon& icon, IconClick click, POINT at);
