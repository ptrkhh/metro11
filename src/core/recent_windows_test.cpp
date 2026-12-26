#include "check.h"
#include "recent_windows.h"
#include <initializer_list>

int main() {
    using V = std::vector<uintptr_t>;
    RecentWindows r;
    const V open{4, 3, 2, 1};
    CHECK(r.Order(open, 0) == open);   // none was in front yet
    r.Front(1, 0);
    r.Front(2, 10'000);
    CHECK((r.Order(open, 10'000) == V{2, 1, 4, 3}));
    CHECK(r.Previous(open, 2, 20'000) == 1);
    CHECK(r.Previous(open, 2, 20'100) == 1);   // that swipe was cancelled
    r.Went(1, 20'200);
    r.Front(1, 20'250);
    CHECK(r.Previous(open, 1, 21'000) == 4);   // soon after: further back
    r.Went(4, 21'100);
    r.Front(4, 21'150);
    CHECK(r.Previous(open, 4, 22'000) == 3);
    CHECK(r.Previous(open, 4, 24'200) == 2);   // it stayed on 4: back to where it began, not to 1, which was only passed
    CHECK((r.Order(open, 24'200) == V{4, 2, 1, 3}));
    r.Went(2, 24'300);
    r.Front(2, 24'350);
    r.Front(3, 24'400);                        // the user chose another one some other way: that ends the walk
    CHECK(r.Previous(open, 3, 24'500) == 2);   // where the swipes ended counts as used, however short
    CHECK((r.Order(open, 24'500) == V{3, 2, 4, 1}));
    CHECK(r.Previous(open, 0, 40'000) == 3);   // from Start: the last one
    CHECK(r.Previous({5}, 5, 50'000) == 0);    // no other
    CHECK(r.Previous({}, 0, 50'000) == 0);
    CHECK(r.Previous({4, 2, 1}, 0, 60'000) == 2);   // 3 has closed
    {   // all of them, one after the other, then round again
        RecentWindows q;
        const V three{1, 2, 3};
        uint64_t t = 0;
        uintptr_t at = 1;
        q.Front(1, t);
        for (const uintptr_t next : std::initializer_list<uintptr_t>{2, 3, 1, 2}) {
            CHECK(q.Previous(three, at, t += 500) == next);
            q.Went(next, t);
            q.Front(next, t);
            at = next;
        }
    }
    {   // the current one comes to the front once more before the swipe is made, as when the charms close: the walk goes on
        RecentWindows q;
        const V three{1, 2, 3};
        q.Front(1, 0);
        CHECK(q.Previous(three, 1, 1'000) == 2);
        q.Front(1, 1'010);
        q.Went(2, 1'200);
        q.Front(2, 1'210);
        CHECK(q.Previous(three, 2, 1'500) == 3);
        // another one that comes to the front then does end it, and the swipe that follows begins no new one
        RecentWindows o;
        o.Front(1, 0);
        CHECK(o.Previous(three, 1, 1'000) == 2);
        o.Front(3, 1'010);
        o.Went(2, 1'200);
        o.Front(2, 1'210);
        CHECK((o.Order(three, 1'300) == V{2, 3, 1}));
        CHECK(o.Previous(three, 2, 1'500) == 3);
    }
    {   // a window closes in mid-walk
        const V open4{1, 2, 3, 4};
        const auto walk = [&] {   // from 1 to 2
            RecentWindows q;
            q.Front(1, 0);
            q.Previous(open4, 1, 1'000);
            q.Went(2, 1'000);
            q.Front(2, 1'000);
            return q;
        };
        RecentWindows next = walk();
        CHECK(next.Previous({1, 2, 4}, 2, 1'500) == 4);   // the next one: it is passed over
        next.Went(4, 1'500);
        next.Front(4, 1'500);
        CHECK(next.Previous({1, 2, 4}, 4, 2'000) == 1);   // and round again
        RecentWindows current = walk();
        current.Front(1, 1'400);   // the one it is at: Windows brings another one
        CHECK(current.Previous({1, 3, 4}, 1, 1'500) == 3);
        RecentWindows unseen = walk();   // the same, before that one's Front
        CHECK(unseen.Previous({1, 3, 4}, 1, 1'500) == 3);
        unseen.Went(3, 1'500);
        unseen.Front(3, 1'500);
        CHECK(unseen.Previous({1, 3, 4}, 3, 2'000) == 4);
    }
    {   // Went without a walk: nothing
        RecentWindows q;
        q.Went(2, 0);
        CHECK((q.Order({1, 2}, 0) == V{1, 2}));
        CHECK(q.Previous({1, 2}, 1, 100) == 2);
    }
}
