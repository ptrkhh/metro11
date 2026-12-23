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
                if (!h.OnKey({uint16_t(n & 0x3F), uint16_t(n), false, false})) put(n);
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
        CHECK(!h.OnKey(Down('C')));
        h.Start(0);
        CHECK(h.OnKey(Down('A')) && h.OnKey(Up(0xA0)) && h.OnKey(Up('A')));
        CHECK(h.Take(out) && Str(out) == "+A-^-A");
        CHECK(h.OnKey(Down('L')));   // came while the first lot was being sent
        CHECK(!h.EndIfEmpty());
        CHECK(h.Take(out) && Str(out) == "+L");
        CHECK(h.EndIfEmpty());
        CHECK(!h.OnKey(Up('L')));
        CHECK(!h.Take(out) && out.empty());
    }
    {   // Win, and what is pressed with it, goes through, and so do those releases, also after Win is let go
        KeyHold h;
        h.OnKey(Down(0x5B)), h.OnKey(Down('C')), h.OnKey(Up(0x5B));
        h.Start(0);
        CHECK(!h.OnKey(Up('C')));
        CHECK(h.OnKey(Down('C')) && h.OnKey(Up('C')));
        CHECK(!h.OnKey(Down(0x5C)) && !h.OnKey(Down('I')) && !h.OnKey(Up(0x5C)) && !h.OnKey(Up('I')));
        CHECK(h.OnKey(Down('I')));
        CHECK(h.Take(out) && Str(out) == "+C-C+I");
    }
    {   // a Win release the hook never saw doesn't let the next typing through, nor Shift's release
        KeyHold h;
        h.OnKey(Down(0x5B)), h.OnKey(Down(0xA0));
        h.Start(0);
        CHECK(h.OnKey(Down('A')) && h.OnKey(Up(0xA0)));
    }
    {   // a release that never came doesn't let the next one through ahead of its press
        KeyHold h;
        h.OnKey(Down(0x5B)), h.OnKey(Down('A'));
        h.Start(0);
        CHECK(h.OnKey(Down('A')) && h.OnKey(Up('A')));
    }
    {   // ends by itself
        KeyHold h;
        CHECK(h.Expire(0, out) && out.empty());   // none is on
        h.Start(100);
        h.OnKey(Down('A'));
        CHECK(!h.Expire(90, out));   // the hook's thread read the clock just before Start did
        CHECK(!h.Expire(2599, out) && out.empty());
        CHECK(h.Expire(2600, out) && Str(out) == "+A");
        CHECK(h.Expire(9999, out) && out.empty());   // over already
        CHECK(!h.OnKey(Up('A')) && !h.Take(out) && h.EndIfEmpty());
        h.Start(100);
        h.OnKey(Up('B'));
        CHECK(h.Expire(UINT64_MAX, out) && Str(out) == "-B");   // at once, as the mode ends
    }
    int more = 0;
    CHECK(OutOfOrder(false, more) == 0 && more > 0);
    CHECK(OutOfOrder(true, more) > 0);
}
