#pragma once
#include <optional>
#include <string>
#include <string_view>

struct EdgeSwipes {   // Windows' own left and right edge swipes switched on?
    bool left = true, right = true;
    bool operator==(const EdgeSwipes&) const = default;
};

// Windows' own values for what the mode changes, saved before the mode changes them.
struct Stock {
    bool taskbarAutoHide = false;
    std::optional<EdgeSwipes> edgeSwipes;   // nullopt: unreadable, so the mode leaves them alone
    std::optional<bool> snapAssist;         // nullopt: a backup from before 2026-12-28, when the mode left it alone
    bool operator==(const Stock&) const = default;
};

// "autohide=0\nleft=1\nright=1\nassist=1\n"; left and right are left out when edgeSwipes is nullopt, assist when snapAssist is.
std::string FormatStock(const Stock& s);
// nullopt unless autohide is there and left and right are both there or both absent. Other keys are ignored.
std::optional<Stock> ParseStock(std::string_view text);
