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

    // full size: as big as the work area, give or take a few pixels, wherever it is
    const RECT work{0, 0, 1920, 1152};
    CHECK(IsFullSize({-9, -9, 1929, 1161}, work));       // the frame overhangs
    CHECK(IsFullSize(work, work));
    CHECK(IsFullSize({0, 0, 1920, 1150}, work));         // a line left for a hidden taskbar
    CHECK(!IsFullSize({717, 6, 1923, 1154}, work));      // 4K Video Downloader+'s saved size
    CHECK(!IsFullSize({-9, -9, 1929, 1000}, work));      // lower
    CHECK(!IsFullSize({-9, 100, 1929, 1161}, work));
    CHECK(!IsFullSize({-9, -9, 1800, 1161}, work));      // narrower
    CHECK(IsFullSize({-9, -400, 1929, 809}, {0, 0, 1920, 1200}));   // slid up for the touch keyboard
    CHECK(IsFullSize({1911, 191, 3849, 1289}, {1920, 200, 3840, 1280}));   // another monitor

    constexpr MaximizeStep Leave = MaximizeStep::Leave, Later = MaximizeStep::LookLater, Maximize = MaximizeStep::Maximize,
                           GiveUp = MaximizeStep::GiveUp;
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
        CHECK(!w.GaveUp(1, saved));
    }
    {   // the app allows no more: as big after our attempt as before it, so left while it is maximized
        FightGuard w;
        CHECK(w.Look(1, 10000, limit) == Later && w.Look(1, 11000, limit) == Maximize);
        CHECK(w.Look(1, 11010, normalSize) == Later && w.Look(1, 11020, limit) == Later && !w.GaveUp(1, limit));
        CHECK(w.Look(1, 12000, limit) == GiveUp && w.GaveUp(1, limit));
        CHECK(w.Look(1, 12250, limit) == Leave && w.Look(1, 90000, saved) == Leave);
        for (const uint64_t t : {95000, 97000, 99000, 101000}) {   // its user restores it: maximized as ever, and left at once
            CHECK(!w.GaveUp(1, normalSize) && w.Look(1, t, normalSize) == Maximize);
            CHECK(w.Look(1, t + 10, limit) == Leave && w.Look(1, t + 1500, limit) == Leave && w.GaveUp(1, limit));
        }
        w.Full(1);                                       // the limit is gone: it stays left all the same, until it closes
        CHECK(w.GaveUp(1, saved) && w.Look(1, 200000, saved) == Leave);
        w.Forget(1);
        CHECK(!w.GaveUp(1, saved) && w.Look(1, 201000, saved) == Later && w.Look(1, 202000, saved) == Maximize);
    }
    {   // made lower once a minute, and again after an attempt (for the touch keyboard, say): one attempt, then left for good
        FightGuard w;
        const SIZE low{1938, 900};
        CHECK(w.Look(1, 10000, low) == Later && w.Look(1, 11000, low) == Maximize);
        CHECK(w.Look(1, 11100, low) == Later && w.Look(1, 12000, low) == GiveUp);
        for (uint64_t t = 70000; t < 3600000; t += 60000) {
            w.Full(1);
            CHECK(w.Look(1, t, low) == Leave && w.Look(1, t + 1000, low) == Leave && w.GaveUp(1, low));
        }
        CHECK(w.Look(1, 3700000, normalSize) == Maximize);   // but maximized when its user restores it
    }
    {   // shrunk again and again: 3 attempts
        FightGuard w;
        CHECK(w.Look(1, 10000, saved) == Later && w.Look(1, 11000, saved) == Maximize);
        w.Full(1);
        CHECK(w.Look(1, 11900, saved) == Later && w.Look(1, 12200, saved) == Maximize);
        w.Full(1);
        CHECK(w.Look(1, 13100, saved) == Later && w.Look(1, 13400, saved) == Maximize);
        w.Full(1);
        CHECK(w.Look(1, 14300, saved) == Later && w.Look(1, 14600, saved) == GiveUp && w.GaveUp(1, saved));
        CHECK(w.Look(1, 14700, normalSize) == Maximize);   // restored by its user: with 3 in 5 s of its own
    }
    {   // shrunk again 2 s after every attempt: 3 attempts too
        FightGuard w;
        for (const uint64_t t : {10000, 13000, 16000}) {
            CHECK(w.Look(1, t, saved) == Later && w.Look(1, t + 1000, saved) == Maximize);
            w.Full(1);
        }
        CHECK(w.Look(1, 19000, saved) == Later && w.Look(1, 20000, saved) == GiveUp && w.GaveUp(1, saved));
        FightGuard plain;   // one that isn't shrunk: only 3 within 5 s count, as ever
        for (const uint64_t t : {10000, 12000, 14000, 16000, 18000}) CHECK(plain.Look(1, t, normalSize) == Maximize);
    }
    {   // the 60 s: an attempt counts until they are over
        FightGuard in, after;
        for (FightGuard* w : {&in, &after})
            for (const uint64_t t : {10000, 13000, 16000}) {
                CHECK(w->Look(1, t, saved) == Later && w->Look(1, t + 1000, saved) == Maximize);
                w->Full(1);
            }
        CHECK(in.Look(1, 70000, saved) == Later && in.Look(1, 71000, saved) == GiveUp);
        CHECK(after.Look(1, 70001, saved) == Later && after.Look(1, 71001, saved) == Maximize);
    }
    {   // a window that isn't shrunk and undoes it 3 times within 5 s: left until it closes, whatever it does
        FightGuard w;
        CHECK(w.Look(1, 10000, normalSize) == Maximize && w.Look(1, 11000, normalSize) == Maximize);
        CHECK(w.Look(1, 12000, normalSize) == Maximize && w.Look(1, 13000, normalSize) == GiveUp);
        w.Full(1);
        CHECK(w.Look(1, 90000, normalSize) == Leave && w.Look(1, 95000, saved) == Leave && w.GaveUp(1, normalSize));
        w.Forget(1);
        CHECK(!w.GaveUp(1, normalSize) && w.Look(1, 96000, normalSize) == Maximize);
    }
    {   // covered: by more than half
        const RECT left{0, 0, 750, 1000}, right{450, 0, 1200, 1000}, whole{0, 0, 1200, 1000};
        CHECK(!IsCovered(left, {}) && !IsCovered(left, {{750, 0, 1200, 1000}}) && !IsCovered({}, {whole}));
        CHECK(!IsCovered(left, {right}) && !IsCovered(right, {left}));   // each as narrow as it goes, on a screen of 1200
        CHECK(IsCovered(left, {whole}) && IsCovered(right, {left, whole}) && IsCovered(left, {left}));
        CHECK(!IsCovered(left, {{375, 0, 1200, 1000}}) && IsCovered(left, {{374, 0, 1200, 1000}}));
        CHECK(IsCovered(left, {{0, 0, 225, 1000}, right}));   // 40% and another 30%
        CHECK(!IsCovered(left, {right, right, {500, 100, 700, 900}}));   // the same 40%
        CHECK(!IsCovered(whole, {{300, 200, 900, 800}}));   // a hole in the middle, 30%
    }
}
