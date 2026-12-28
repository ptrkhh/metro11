#include "mode.h"
#include "files.h"

std::filesystem::path BackupPath() { return DataDir() / L"stock-backup.txt"; }

EnterResult EnterMode(const WindowsSettings& w, const std::filesystem::path& backup) {
    const auto text = ReadWholeFile(backup);
    std::error_code ec;
    if (!text && (std::filesystem::exists(backup, ec) || ec)) {
        // Not a missing backup: after a crash Windows holds the mode's own values, so they are not the originals.
        Log("mode: backup exists but can't be read; leaving Windows alone");
        return {};
    }
    std::optional<Stock> stock = text ? ParseStock(*text) : std::nullopt;
    if (!stock) {
        // No backup: Windows' current values are the originals. A broken one: Windows' defaults are the best guess.
        if (text) Log("mode: broken backup, assuming Windows' defaults");
        stock = text ? Stock{false, EdgeSwipes{}, true} : Stock{w.readTaskbarAutoHide(), w.readEdgeSwipes(), w.readSnapAssist()};
        if (!WriteFileAtomic(backup, FormatStock(*stock))) return {};
    } else if (!stock->snapAssist) {   // an older version's: Snap Assist is still as Windows had it
        stock->snapAssist = w.readSnapAssist();
        if (!WriteFileAtomic(backup, FormatStock(*stock))) return {};
    }
    w.writeTaskbarAutoHide(true);
    w.writeSnapAssist(false);
    return {true, stock->edgeSwipes && w.writeEdgeSwipes({false, false})};
}

bool ExitMode(const WindowsSettings& w, const std::filesystem::path& backup) {
    const auto text = ReadWholeFile(backup);
    if (!text) return false;   // missing or unreadable: keep it and try again later
    std::optional<Stock> stock = ParseStock(*text);
    if (!stock) {
        Log("mode: broken backup, restoring Windows' defaults");   // the same guess EnterMode makes
        stock = Stock{false, EdgeSwipes{}, true};
    }
    bool ok = w.writeTaskbarAutoHide(stock->taskbarAutoHide);
    if (stock->snapAssist && !w.writeSnapAssist(*stock->snapAssist)) ok = false;
    if (stock->edgeSwipes && !w.writeEdgeSwipes(*stock->edgeSwipes)) {
        w.saveEdgeSwipes(*stock->edgeSwipes);   // at least the next sign-in gets them back
        ok = false;
    }
    if (ok) {
        std::error_code ignored;
        std::filesystem::remove(backup, ignored);
    }
    return ok;
}
