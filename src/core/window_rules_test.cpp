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

    // full size: the whole work area, give or take a few pixels
    const RECT work{0, 0, 1920, 1152};
    CHECK(FillsWorkArea({-9, -9, 1929, 1161}, work));       // the frame overhangs
    CHECK(FillsWorkArea(work, work));
    CHECK(FillsWorkArea({0, 0, 1920, 1150}, work));         // a line left for a hidden taskbar
    CHECK(!FillsWorkArea({717, 6, 1923, 1154}, work));      // 4K Video Downloader+'s saved size
    CHECK(!FillsWorkArea({-9, -9, 1929, 1000}, work));      // each side counts
    CHECK(!FillsWorkArea({-9, 100, 1929, 1161}, work));
    CHECK(!FillsWorkArea({-9, -9, 1800, 1161}, work));
    CHECK(FillsWorkArea({1911, 191, 3849, 1289}, {1920, 200, 3840, 1280}));   // another monitor

    constexpr MaximizeStep Leave = MaximizeStep::Leave, Later = MaximizeStep::LookLater, Maximize = MaximizeStep::Maximize;
    const SIZE normalSize{}, saved{1206, 1148}, limit{800, 600};
    {   // a normal window: at once; for a second after it, only a later look
        FightGuard w;
        CHECK(w.Look(1, 10000, normalSize) == Maximize);
        CHECK(w.Look(1, 10300, normalSize) == Later && w.Look(1, 10999, normalSize) == Later);
        CHECK(w.Look(2, 10300, normalSize) == Maximize);   // another window
        CHECK(w.Look(1, 11000, normalSize) == Maximize);
        w.Forget(1);
        CHECK(w.Look(1, 11001, normalSize) == Maximize);
    }
    {   // the app sets its saved size within that second: once the second is over
        FightGuard w;
        CHECK(w.Look(1, 10000, normalSize) == Maximize);
        w.Full(1);
        CHECK(w.Look(1, 10900, saved) == Later && w.Look(1, 10999, saved) == Later);
        CHECK(w.Look(1, 11000, saved) == Maximize);
    }
    {   // shrunk at another time: only if it still is after a second, as Windows itself may be resizing it
        FightGuard w;
        CHECK(w.Look(1, 10000, saved) == Later && w.Look(1, 10999, saved) == Later);
        w.Full(1);
        CHECK(w.Look(1, 20000, saved) == Later && w.Look(1, 20999, saved) == Later);
        CHECK(w.Look(1, 21000, saved) == Maximize);
        w.Full(1);                                       // hours later, to the same size
        CHECK(w.Look(1, 90000, saved) == Later && w.Look(1, 91000, saved) == Maximize);
        CHECK(!w.GaveUp(1));
    }
    {   // the app allows no more: as big after our attempt as before it, so left
        FightGuard w;
        CHECK(w.Look(1, 10000, limit) == Later && w.Look(1, 11000, limit) == Maximize);
        CHECK(w.Look(1, 11010, normalSize) == Later && w.Look(1, 11020, limit) == Later && !w.GaveUp(1));
        CHECK(w.Look(1, 12000, limit) == Leave && w.GaveUp(1));
        CHECK(w.Look(1, 90000, saved) == Leave && w.Look(1, 95000, normalSize) == Leave);
        w.Forget(1);
        CHECK(!w.GaveUp(1));
    }
    {   // shrunk again and again: 3 attempts
        FightGuard w;
        CHECK(w.Look(1, 10000, saved) == Later && w.Look(1, 11000, saved) == Maximize);
        w.Full(1);
        CHECK(w.Look(1, 11900, saved) == Later && w.Look(1, 12200, saved) == Maximize);
        w.Full(1);
        CHECK(w.Look(1, 13100, saved) == Later && w.Look(1, 13400, saved) == Maximize);
        w.Full(1);
        CHECK(w.Look(1, 14300, saved) == Later && w.Look(1, 14600, saved) == Leave && w.GaveUp(1));
    }
}
