// tray_icons_test.cpp
#include <algorithm>
#include <cstring>
#include <iterator>
#include <memory>
#include <random>
#include "check.h"
#include "tray_icons.h"

namespace {
// What Shell_NotifyIcon sends, written out again here: a wrong field in tray_icons.cpp shows.
struct Msg {
    DWORD signature = 0x34753423, message = 0;
    DWORD size = 956, window = 0, id = 0, flags = 0, callback = 0, icon = 0;
    wchar_t tip[128] = {};
    DWORD state = 0, stateMask = 0;
    wchar_t info[256] = {};
    DWORD version = 0;
    wchar_t title[64] = {};
    DWORD infoFlags = 0;
    GUID guid{};
    DWORD balloonIcon = 0;

    Msg() = default;
    Msg(DWORD m, DWORD w, DWORD i, DWORD f) : message(m), window(w), id(i), flags(f) {}
    void Tip(const wchar_t* s) { wcscpy_s(tip, s); }
};
static_assert(sizeof(Msg) == 964);

struct Where {
    DWORD magic = 0x34753423, message = 1, size = 40, padding = 0, window = 0, id = 0;
    GUID guid{};
};
static_assert(sizeof(Where) == 40);

constexpr GUID kSome = {0x11223344, 0x5566, 0x7788, {1, 2, 3, 4, 5, 6, 7, 8}};

// Random bytes, mostly with a head that gets them past the first checks. Each lot in a heap buffer of exactly its size,
// and again right before a page that can't be read: reading beyond the size crashes there.
void Garbage(const TrayIcons::Draw& draw) {
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    const size_t page = si.dwPageSize;
    auto* const pages = static_cast<uint8_t*>(VirtualAlloc(nullptr, 2 * page, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD old;
    CHECK(pages && page >= 1100 && VirtualProtect(pages + page, page, PAGE_NOACCESS, &old));
    std::mt19937 random(1);
    TrayIcons t;
    for (int n = 0; n < 20000; ++n) {
        uint8_t bytes[1100];
        for (uint8_t& b : bytes) b = static_cast<uint8_t>(random());
        if (random() % 4) {
            const DWORD head[] = {0x34753423, DWORD(random() % 6)};   // signature and message
            std::memcpy(bytes, head, sizeof head);
        }
        if (random() % 2) {
            const DWORD icon[] = {DWORD(random() % 8), DWORD(random() % 4)};   // window and id: some are met again
            std::memcpy(bytes + 12, icon, sizeof icon);
        }
        const size_t size = random() % (sizeof bytes + 1);
        const auto heap = std::make_unique<uint8_t[]>(size);
        std::memcpy(heap.get(), bytes, size);
        uint8_t* const last = pages + page - size;
        std::memcpy(last, bytes, size);
        for (const uint8_t* data : {static_cast<const uint8_t*>(heap.get()), static_cast<const uint8_t*>(last)}) {
            t.OnData(data, size, random() % 2 != 0, draw);
            ParseWhere(data, size);
        }
    }
    CHECK(!t.All().empty());   // some got in
    for (const TrayIcon& i : t.All()) CHECK(i.tip.size() <= 128);
    VirtualFree(pages, 0, MEM_RELEASE);
}
}

int main() {
    int draws = 0;
    const TrayIcons::Draw draw = [&](uint32_t) {
        ++draws;
        return std::make_shared<const Pixels>(Pixels{1, 1, {0, 0, 0, 255}});
    };
    TrayIcons t;
    Msg add = Msg(NIM_ADD, 0x100, 7, NIF_MESSAGE | NIF_ICON | NIF_TIP);
    add.callback = 0x8001; add.Tip(L"one");
    CHECK(t.OnData(&add, sizeof add, false, draw));            // Explorer has it already and says no: yes all the same
    CHECK(t.All().size() == 1 && t.All()[0].Shown() && t.All()[0].tip == L"one" && t.All()[0].version == 0 && draws == 1);
    Msg v = Msg(NIM_SETVERSION, 0x100, 7, 0); v.version = 4;
    CHECK(t.OnData(&v, sizeof v, false, draw) && t.All()[0].version == 4);
    Msg tip = Msg(NIM_MODIFY, 0x100, 7, NIF_TIP); tip.Tip(L"two");
    const unsigned before = t.Changes();
    CHECK(t.OnData(&tip, sizeof tip, false, draw) && t.All()[0].tip == L"two" && t.Changes() != before && draws == 1);
    const unsigned same = t.Changes();
    CHECK(t.OnData(&tip, sizeof tip, false, draw) && t.Changes() == same);   // nothing new: no change
    Msg balloon = Msg(NIM_MODIFY, 0x100, 7, NIF_INFO); balloon.version = 3;   // the time of a balloon, not a version
    CHECK(t.OnData(&balloon, sizeof balloon, true, draw) && t.All()[0].version == 4);
    Msg stranger = Msg(NIM_MODIFY, 0x200, 1, NIF_MESSAGE | NIF_ICON); stranger.callback = 0x8002;
    CHECK(!t.OnData(&stranger, sizeof stranger, false, draw) && t.All().size() == 1);   // it must be added
    CHECK(t.OnData(&stranger, sizeof stranger, true, draw) && t.All().size() == 2);     // Explorer had it from before metro11
    Msg hide = Msg(NIM_MODIFY, 0x200, 1, NIF_STATE); hide.state = hide.stateMask = NIS_HIDDEN;
    CHECK(t.OnData(&hide, sizeof hide, true, draw) && !t.All()[1].Shown());
    Msg g = Msg(NIM_ADD, 0x300, 1, NIF_MESSAGE | NIF_GUID); g.callback = 1; g.guid = kSome; g.version = 4;
    CHECK(t.OnData(&g, sizeof g, true, draw) && t.All()[2].version == 4);
    g.window = 0x301; g.id = 2;                                 // the program started anew
    CHECK(t.OnData(&g, sizeof g, true, draw) && t.All().size() == 3 && t.All()[2].window == 0x301 && t.All()[2].id == 2);
    CHECK(FindIcon(t.All(), 0, 0, kSome) == &t.All()[2] && FindIcon(t.All(), 0x100, 7, GUID{}) == &t.All()[0]);
    CHECK(!FindIcon(t.All(), 0x100, 8, GUID{}));
    Msg old = Msg(NIM_ADD, 0x400, 1, NIF_MESSAGE | NIF_GUID); old.callback = 1; old.guid = {0x7820ae73, 0x23e3, 0x4229, {0x82, 0xc1, 0xe4, 0x1c, 0xb6, 0x7d, 0x5b, 0x9c}};
    CHECK(t.OnData(&old, sizeof old, true, draw) && !t.All()[3].Shown());   // Explorer's old volume icon
    CHECK(t.OnData(&add, 8 + 24 - 1, true, draw) && !t.OnData(&add, 4, false, draw) && !t.OnData(nullptr, 0, false, draw));   // too short: Explorer's answer
    Msg endless = Msg(NIM_ADD, 0x500, 1, NIF_MESSAGE | NIF_TIP); endless.callback = 1; std::fill(std::begin(endless.tip), std::end(endless.tip), L'x');
    CHECK(t.OnData(&endless, sizeof endless, true, draw) && t.All().back().tip.size() == 128);
    CHECK(t.OnData(&endless, 8 + 24 + 20, true, draw) && t.All().back().tip.size() == 10);   // a short one: only what is there
    Msg del = Msg(NIM_DELETE, 0x100, 7, 0);
    CHECK(t.OnData(&del, sizeof del, false, draw) && !t.OnData(&del, sizeof del, false, draw));
    CHECK(t.Drop([](uint32_t w) { return w != 0x200; }) && !t.Drop([](uint32_t) { return true; }));

    // where an icon is
    Where q;
    q.window = 0x100; q.id = 7; q.guid = kSome;
    auto p = ParseWhere(&q, sizeof q);
    CHECK(p && !p->rightBottom && p->window == 0x100 && p->id == 7 && p->guid == kSome);
    q.message = 2;
    p = ParseWhere(&q, sizeof q);
    CHECK(p && p->rightBottom);
    CHECK(!ParseWhere(&q, sizeof q - 1) && !ParseWhere(nullptr, 0));
    q.message = 3;
    CHECK(!ParseWhere(&q, sizeof q));

    // clicks
    TrayIcon i{.window = 1, .id = 7, .callback = 0x8001};
    using P = std::pair<WPARAM, LPARAM>;
    CHECK((ClickMessages(i, IconClick::Tap, {500, 900}) == std::vector<P>{{7, WM_LBUTTONDOWN}, {7, WM_LBUTTONUP}}));
    i.version = 3;
    CHECK((ClickMessages(i, IconClick::Menu, {500, 900}) == std::vector<P>{{7, WM_RBUTTONDOWN}, {7, WM_RBUTTONUP}, {7, WM_CONTEXTMENU}}));
    i.version = 4;
    const WPARAM at = MAKEWPARAM(500, 900);
    CHECK((ClickMessages(i, IconClick::DoubleTap, {500, 900}) == std::vector<P>{{at, MAKELPARAM(WM_LBUTTONDBLCLK, 7)}, {at, MAKELPARAM(WM_LBUTTONUP, 7)}, {at, MAKELPARAM(NIN_SELECT, 7)}}));

    Garbage(draw);
}
