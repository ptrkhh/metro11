#include "stock.h"

std::string FormatStock(const Stock& s) {
    std::string text = s.taskbarAutoHide ? "autohide=1\n" : "autohide=0\n";
    if (s.edgeSwipes) {
        text += s.edgeSwipes->left ? "left=1\n" : "left=0\n";
        text += s.edgeSwipes->right ? "right=1\n" : "right=0\n";
    }
    if (s.snapAssist) text += *s.snapAssist ? "assist=1\n" : "assist=0\n";
    return text;
}

std::optional<Stock> ParseStock(std::string_view text) {
    std::optional<bool> autoHide, left, right, assist;
    while (!text.empty()) {
        const size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        if (line.empty()) continue;
        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) return std::nullopt;
        const std::string_view key = line.substr(0, eq), value = line.substr(eq + 1);
        std::optional<bool>* slot = key == "autohide" ? &autoHide : key == "left" ? &left : key == "right" ? &right : key == "assist" ? &assist : nullptr;
        if (!slot) continue;   // a key from a newer version
        if (value != "0" && value != "1") return std::nullopt;
        *slot = value == "1";
    }
    if (!autoHide || left.has_value() != right.has_value()) return std::nullopt;
    Stock s{.taskbarAutoHide = *autoHide, .snapAssist = assist};
    if (left) s.edgeSwipes = EdgeSwipes{*left, *right};
    return s;
}
