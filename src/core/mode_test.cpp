#include "check.h"
#include "denied.h"
#include "files.h"
#include "mode.h"
#include <windows.h>
#include <aclapi.h>

// Makes `file` unreadable with a deny-read ACE while it can still be replaced, so a read that fails can't be
// mistaken for a missing file by a write that fails too (a share lock would block both). Undone on destruction.
struct ReadDenied {
    std::filesystem::path file;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    PACL original = nullptr;

    explicit ReadDenied(std::filesystem::path f) : file(std::move(f)) {
        CHECK(GetNamedSecurityInfoW(file.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &original,
                                    nullptr, &descriptor) == ERROR_SUCCESS);
        BYTE everyone[SECURITY_MAX_SID_SIZE];
        DWORD size = sizeof everyone;
        CHECK(CreateWellKnownSid(WinWorldSid, nullptr, everyone, &size));
        EXPLICIT_ACCESSW deny{};
        deny.grfAccessPermissions = FILE_READ_DATA;
        deny.grfAccessMode = DENY_ACCESS;
        BuildTrusteeWithSidW(&deny.Trustee, everyone);
        PACL denied = nullptr;
        CHECK(SetEntriesInAclW(1, &deny, original, &denied) == ERROR_SUCCESS);
        Apply(denied);
        LocalFree(denied);
    }
    ~ReadDenied() {
        Apply(original);
        LocalFree(descriptor);
    }
    void Apply(PACL dacl) {
        CHECK(SetNamedSecurityInfoW(const_cast<wchar_t*>(file.c_str()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, dacl,
                                    nullptr) == ERROR_SUCCESS);
    }
};

struct FakeWindows {
    bool autoHide = false;
    std::optional<EdgeSwipes> swipes = EdgeSwipes{true, true};   // nullopt: unreadable
    bool swipesWritable = true;                                  // false: the live switch refuses
    bool autoHideWritable = true;                                // false: the taskbar refuses
    std::optional<EdgeSwipes> saved;                             // the last registry-only save
    bool assist = true;
    bool assistWritable = true;                                  // false: the registry refuses

    WindowsSettings Api() {
        return {
            [this] { return autoHide; },
            [this](bool on) {
                if (!autoHideWritable) return false;
                autoHide = on;
                return true;
            },
            [this] { return swipes; },
            [this](EdgeSwipes s) {
                if (!swipesWritable || !swipes) return false;
                swipes = s;
                return true;
            },
            [this](EdgeSwipes s) { saved = s; },
            [this] { return assist; },
            [this](bool on) {
                if (!assistWritable) return false;
                assist = on;
                return true;
            },
        };
    }
};

int main() {
    const auto dir = std::filesystem::temp_directory_path() / L"metro11-mode-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto backup = dir / L"stock-backup.txt";
    const Stock original{false, EdgeSwipes{true, true}, true};

    {   // enter, then exit: the originals come back and the backup goes
        FakeWindows win;
        const EnterResult r = EnterMode(win.Api(), backup);
        CHECK(r.ok && r.edgeSwipesOff);
        CHECK(win.autoHide && win.swipes == EdgeSwipes{false, false} && !win.assist);
        CHECK(ParseStock(*ReadWholeFile(backup)) == original);
        CHECK(ExitMode(win.Api(), backup));
        CHECK(!win.autoHide && win.swipes == EdgeSwipes{true, true} && win.assist);
        CHECK(!std::filesystem::exists(backup));
    }
    {   // entering again (a second start, or a restart after a crash) keeps the first backup
        FakeWindows win;
        EnterMode(win.Api(), backup);
        EnterMode(win.Api(), backup);   // Windows now holds the mode's values
        CHECK(ParseStock(*ReadWholeFile(backup)) == original);
        CHECK(ExitMode(win.Api(), backup));
        CHECK(!win.autoHide && win.swipes == EdgeSwipes{true, true});
    }
    {   // the user had Snap Assist off: it stays off
        FakeWindows win;
        win.assist = false;
        CHECK(EnterMode(win.Api(), backup).ok && !win.assist);
        CHECK(ExitMode(win.Api(), backup) && !win.assist);
    }
    for (const bool assist : {true, false}) {   // an older version's backup has no Snap Assist: it is added, the rest stays
        FakeWindows win;
        win.autoHide = true;
        win.swipes = EdgeSwipes{false, false};
        win.assist = assist;
        CHECK(WriteFileAtomic(backup, "autohide=0\nleft=1\nright=1\n"));
        CHECK(EnterMode(win.Api(), backup).ok && !win.assist);
        CHECK(ParseStock(*ReadWholeFile(backup)) == Stock{false, EdgeSwipes{true, true}, assist});
        CHECK(ExitMode(win.Api(), backup) && win.assist == assist);
    }
    {   // one that is left by an older version, with the mode off since: Snap Assist isn't touched
        FakeWindows win;
        win.assist = false;
        CHECK(WriteFileAtomic(backup, "autohide=0\nleft=1\nright=1\n"));
        CHECK(ExitMode(win.Api(), backup) && !win.assist);
    }
    {   // Snap Assist can't be put back: the backup stays for another try
        FakeWindows win;
        CHECK(EnterMode(win.Api(), backup).ok);
        win.assistWritable = false;
        CHECK(!ExitMode(win.Api(), backup) && std::filesystem::exists(backup));
        win.assistWritable = true;
        CHECK(ExitMode(win.Api(), backup) && win.assist);
    }
    {   // edge swipes that can't be read are left alone
        FakeWindows win;
        win.swipes = std::nullopt;
        const EnterResult r = EnterMode(win.Api(), backup);
        CHECK(r.ok && !r.edgeSwipesOff && win.autoHide);
        CHECK(ParseStock(*ReadWholeFile(backup)) == Stock{false, std::nullopt, true});
        CHECK(ExitMode(win.Api(), backup));
        CHECK(!win.autoHide);
    }
    {   // the live switch refuses (unknown layout): the swipes stay on; exit saves them for the next
        // sign-in and keeps the backup for another try
        FakeWindows win;
        win.swipesWritable = false;
        const EnterResult r = EnterMode(win.Api(), backup);
        CHECK(r.ok && !r.edgeSwipesOff && win.swipes == EdgeSwipes{true, true});
        CHECK(!ExitMode(win.Api(), backup));
        CHECK(win.saved == EdgeSwipes{true, true} && !win.autoHide);
        CHECK(std::filesystem::exists(backup));
        std::filesystem::remove(backup);
    }
    {   // nor is it "no backup" when not even that can be told: it isn't written over, and Windows is left alone
        FakeWindows win;
        win.autoHide = true;
        CHECK(WriteFileAtomic(backup, FormatStock(original)));
        const bool entered = WhileDenied(backup, [&] { return EnterMode(win.Api(), backup).ok; });
        CHECK(!entered);
        CHECK(ParseStock(*ReadWholeFile(backup)) == original);
        std::filesystem::remove(backup);
    }
    {   // exit without a backup changes nothing
        FakeWindows win;
        win.autoHide = true;
        CHECK(!ExitMode(win.Api(), backup));
        CHECK(win.autoHide);
    }
    {   // a broken backup counts as Windows' defaults
        FakeWindows win;
        win.autoHide = true;
        CHECK(WriteFileAtomic(backup, "garbage"));
        CHECK(EnterMode(win.Api(), backup).ok);
        CHECK(ParseStock(*ReadWholeFile(backup)) == original);
        std::filesystem::remove(backup);
    }
    {   // exit with a broken backup restores Windows' defaults, the same assumption entering makes
        FakeWindows win;
        win.autoHide = true;
        win.swipes = EdgeSwipes{false, false};
        CHECK(WriteFileAtomic(backup, "garbage"));
        CHECK(ExitMode(win.Api(), backup));
        CHECK(!win.autoHide && win.swipes == EdgeSwipes{true, true});
        CHECK(!std::filesystem::exists(backup));
    }
    {   // a taskbar write that fails on exit keeps the backup for another try
        FakeWindows win;
        CHECK(EnterMode(win.Api(), backup).ok);
        win.autoHideWritable = false;
        CHECK(!ExitMode(win.Api(), backup));
        CHECK(std::filesystem::exists(backup));
        std::filesystem::remove(backup);
    }
    {   // a backup that exists but can't be read: Windows holds the mode's own values after a crash, so entering
        // must change nothing and must not write a backup from them
        FakeWindows win;
        win.autoHide = true;
        win.swipes = EdgeSwipes{false, false};
        CHECK(WriteFileAtomic(backup, FormatStock(original)));
        {
            const ReadDenied denied(backup);
            CHECK(!ReadWholeFile(backup));
            CHECK(!EnterMode(win.Api(), backup).ok);
            CHECK(win.autoHide && win.swipes == EdgeSwipes{false, false});
        }
        CHECK(ParseStock(*ReadWholeFile(backup)) == original);
        std::filesystem::remove(backup);
    }
    {   // no backup can be written: nothing changes
        FakeWindows win;
        CHECK(!EnterMode(win.Api(), dir / L"no-such-dir" / L"b.txt").ok);
        CHECK(!win.autoHide && win.swipes == EdgeSwipes{true, true});
    }
    CHECK(BackupPath() == DataDir() / L"stock-backup.txt");
    std::filesystem::remove_all(dir);
}
