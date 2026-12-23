// key_hold_test.cpp
#include <atomic>
#include <string>
#include <thread>
#include "key_hold.h"
#include "check.h"

static HeldKey Down(int vk) { return {uint16_t(vk), 0, false, false}; }
static HeldKey Up(int vk) { return {uint16_t(vk), 0, false, true}; }
static std::string Str(const std::vector<HeldKey>& v) {
    std::string s;
    for (const HeldKey& k : v) s += k.up ? '-' : '+', s += k.vk == 0xA0 ? '^' : char(k.vk);
    return s;
}

static volatile int g_spin = 0;

// Keys go on coming while the held ones are sent. Returns how many overtook another; `more`: rounds that took several
// lots. `atOnce` takes the held keys and ends the holding in one step: that must show the fault, else this tests nothing.
static int OutOfOrder(bool atOnce, int& more) {
    int wrong = 0;
    for (int round = 0; round < 2000; ++round) {
        KeyHold h;
        std::mutex m;
        std::vector<int> stream;   // what the foreground window would get
        const auto put = [&](int n) { std::lock_guard l(m); stream.push_back(n); };
        std::atomic<bool> over = false;
        std::atomic<int> pressed = 0;
        h.Start(0);
        std::thread keyboard([&] {
            for (int n = 1, after = 0; after < 20; ++n) {
                if (over) ++after;
                if (!h.OnKey({uint16_t(n & 0x3F), uint16_t(n), false, false}, 0)) put(n);
                pressed = n;
                for (int i = 0; i < 300; ++i) g_spin = g_spin + 1;
            }
        });
        while (pressed < 5) {}
        std::vector<HeldKey> keys;
        const auto send = [&] { for (const HeldKey& k : keys) put(k.scan); };
        int lots = 0;
        if (atOnce) h.Expire(UINT64_MAX, keys), send();
        else do { h.Take(keys), send(), ++lots; } while (!h.EndIfEmpty());
        over = true;
        keyboard.join();
        more += lots > 1;
        for (size_t i = 0; i < stream.size(); ++i) wrong += stream[i] != int(i) + 1;
    }
    return wrong;
}

int main() {
    std::vector<HeldKey> out;
    {   // nothing is held before Start; then all in order, over several Takes, until one finds nothing
        KeyHold h;
        CHECK(!h.OnKey(Down('C'), 0));
        h.Start(0);
        CHECK(h.OnKey(Down('A'), 0) && h.OnKey(Up(0xA0), 0) && h.OnKey(Up('A'), 0));
        CHECK(h.Take(out) && Str(out) == "+A-^-A");
        CHECK(h.OnKey(Down('L'), 0));   // came while the first lot was being sent
        CHECK(!h.EndIfEmpty());
        CHECK(h.Take(out) && Str(out) == "+L");
        CHECK(h.EndIfEmpty());
        CHECK(!h.OnKey(Up('L'), 0));
        CHECK(!h.Take(out) && out.empty());
    }
    {   // Win, and what is pressed with it, goes through, and so do those releases, also after Win is let go
        KeyHold h;
        h.OnKey(Down(0x5B), 0), h.OnKey(Down('C'), 0), h.OnKey(Up(0x5B), 0);
        h.Start(0);
        CHECK(!h.OnKey(Up('C'), 0));
        CHECK(h.OnKey(Down('C'), 0) && h.OnKey(Up('C'), 0));
        CHECK(!h.OnKey(Down(0x5C), 0) && !h.OnKey(Down('I'), 0) && !h.OnKey(Up(0x5C), 0) && !h.OnKey(Up('I'), 0));
        CHECK(h.OnKey(Down('I'), 0));
        CHECK(h.Take(out) && Str(out) == "+C-C+I");
    }
    {   // a Win release the hook never saw doesn't let the next typing through, nor Shift's release
        KeyHold h;
        h.OnKey(Down(0x5B), 0), h.OnKey(Down(0xA0), 0);
        h.Start(0);
        CHECK(h.OnKey(Down('A'), 0) && h.OnKey(Up(0xA0), 0));
    }
    {   // a release that never came doesn't let the next one through ahead of its press
        KeyHold h;
        h.OnKey(Down(0x5B), 0), h.OnKey(Down('A'), 0);
        h.Start(0);
        CHECK(h.OnKey(Down('A'), 0) && h.OnKey(Up('A'), 0));
    }
    {   // ends by itself
        KeyHold h;
        CHECK(h.Expire(0, out) && out.empty());   // none is on
        h.Start(100);
        h.OnKey(Down('A'), 0);
        CHECK(!h.Expire(90, out));   // the hook's thread read the clock just before Start did
        CHECK(!h.Expire(2599, out) && out.empty());
        CHECK(h.Expire(2600, out) && Str(out) == "+A");
        CHECK(h.Expire(9999, out) && out.empty());   // over already
        CHECK(!h.OnKey(Up('A'), 0) && !h.Take(out) && h.EndIfEmpty());
        h.Start(100);
        h.OnKey(Up('B'), 0);
        CHECK(h.Expire(UINT64_MAX, out) && Str(out) == "-B");   // at once, as the mode ends
    }
    {   // the wait for Windows Search
        SearchWait w;
        w.Start(1000);
        CHECK(w.Look(SearchWait::Ours, 1010) == SearchWait::Wait && w.Look(SearchWait::Search, 1020) == SearchWait::Send);
        CHECK(w.Look(SearchWait::Ours, 2999) == SearchWait::Wait && w.Look(SearchWait::Ours, 3000) == SearchWait::TooLate);
        w.Start(5000);   // another program in front: only 300 ms, but in one go
        CHECK(w.Look(SearchWait::Another, 5010) == SearchWait::Wait && w.Look(SearchWait::Another, 5309) == SearchWait::Wait);
        CHECK(w.Look(SearchWait::Ours, 5320) == SearchWait::Wait && w.Look(SearchWait::Another, 5330) == SearchWait::Wait);
        CHECK(w.Look(SearchWait::Another, 5629) == SearchWait::Wait && w.Look(SearchWait::Another, 5630) == SearchWait::Elsewhere);
        w.Start(6000);   // the last wait's doesn't count
        CHECK(w.Look(SearchWait::Another, 6010) == SearchWait::Wait);
    }
    {   // the rest of a dropped word, until a second without a character
        RestOfWord r;
        CHECK(!r.Covers(5000) && !r.OnChar(5000, L'a') && !r.OnChar(5001, L'b'));   // none was dropped
        r.Begin(5000);
        CHECK(r.OnChar(5900, L'a') && r.OnChar(6800, L' ') && r.Covers(7799));
        CHECK(!r.Covers(7800) && !r.OnChar(7800, L'a') && !r.OnChar(7801, L'b'));   // a new word
        r.Begin(9000);
        r.Forget();
        CHECK(!r.Covers(9001) && !r.OnChar(9001, L'a'));
        // Enter ends the word: that one is ignored, the next one works. Ctrl + Enter's character too.
        for (const wchar_t enter : {L'\r', L'\n'}) {
            r.Begin(10000);
            CHECK(r.OnChar(10100, enter) && !r.Covers(10101) && !r.OnChar(10101, enter));
        }
        // The second counts from the last key, not from the drop: a drop long after it starts none.
        r.Begin(20000);   // the drop's last key
        CHECK(!r.Covers(21500) && !r.OnChar(21500, L'c'));
    }
    {   // when the last press was held, for the second after a drop
        KeyHold h;
        h.OnKey(Down('A'), 50);
        CHECK(h.LastPress() == 0);   // not held
        h.Start(100);
        h.OnKey(Down('A'), 300);
        h.OnKey(Up('A'), 400);       // a release is no typing
        CHECK(h.LastPress() == 300);
        h.Take(out);
        CHECK(h.LastPress() == 300);
        h.OnKey(Down(0x0D), 500);    // Enter ends the word: a drop after it has no rest to ignore
        CHECK(h.LastPress() == 0);
        h.OnKey(Down('B'), 600);
        CHECK(h.LastPress() == 600);
    }
    int more = 0;
    CHECK(OutOfOrder(false, more) == 0 && more > 0);
    CHECK(OutOfOrder(true, more) > 0);
}
