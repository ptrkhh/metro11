#include "check.h"
#include "window_rules.h"

int main() {
    const WindowFacts normal{.className = L"Notepad", .exe = L"notepad.exe"};
    const std::vector<std::wstring> none;
    CHECK(IsManaged(normal, none) && NeedsMaximize(normal, none));

    auto with = [&](auto change) {
        WindowFacts f = normal;
        change(f);
        return f;
    };
    // not main windows
    CHECK(!IsManaged(with([](WindowFacts& f) { f.visible = false; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.cloaked = true; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.child = true; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.owned = true; }), none));        // dialogs
    CHECK(!IsManaged(with([](WindowFacts& f) { f.toolWindow = true; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.sizable = false; }), none));     // fixed size
    CHECK(!IsManaged(with([](WindowFacts& f) { f.maximizeBox = false; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.ours = true; }), none));
    CHECK(!IsManaged(with([](WindowFacts& f) { f.className = L"Shell_TrayWnd"; }), none));
    CHECK(!IsManaged(normal, {L"NOTEPAD.EXE"}));   // excluded, any case
    CHECK(IsManaged(normal, {L"vlc.exe"}));
    CHECK(IsExcluded(L"notepad.exe", {L"vlc.exe", L"NOTEPAD.EXE"}) && !IsExcluded(L"notepad.exe", none));

    // the shell's Open/Save and folder pickers are the one dialog that is managed
    const WindowFacts picker = with([](WindowFacts& f) {
        f.owned = true;
        f.maximizeBox = false;
        f.fileDialog = true;
        f.className = L"#32770";
    });
    CHECK(IsManaged(picker, none) && NeedsMaximize(picker, none));
    CHECK(!IsManaged(with([&](WindowFacts& f) { f = picker; f.sizable = false; }), none));   // fixed size
    CHECK(!IsManaged(picker, {L"notepad.exe"}));                                              // excluded app

    // managed, but already as it should be
    CHECK(!NeedsMaximize(with([](WindowFacts& f) { f.minimized = true; }), none));
    CHECK(!NeedsMaximize(with([](WindowFacts& f) { f.maximized = true; }), none));
    CHECK(!NeedsMaximize(with([](WindowFacts& f) { f.arranged = true; }), none));   // snapped
    CHECK(!NeedsMaximize(with([](WindowFacts& f) { f.coversMonitor = true; }), none));

    // give up after 3 attempts within 5 s, until the window closes
    FightGuard g;
    CHECK(g.Allow(1, 0) && g.Allow(1, 1000) && g.Allow(1, 2000));
    CHECK(!g.Allow(1, 3000));
    CHECK(!g.Allow(1, 60000));   // stays given up
    CHECK(g.Allow(2, 3000));     // other windows are unaffected
    g.Forget(1);
    CHECK(g.Allow(1, 70000));
    FightGuard spread;           // attempts spread out are fine
    CHECK(spread.Allow(7, 0) && spread.Allow(7, 6000) && spread.Allow(7, 12000) && spread.Allow(7, 18000));
}
