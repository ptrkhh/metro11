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
    bool operator==(const Stock&) const = default;
};

// "autohide=0\nleft=1\nright=1\n"; left and right are left out when edgeSwipes is nullopt.
std::string FormatStock(const Stock& s);
// nullopt unless autohide is there and left and right are both there or both absent. Other keys are ignored.
std::optional<Stock> ParseStock(std::string_view text);
