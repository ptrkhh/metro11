#include "check.h"
#include "glide.h"

int main() {
    CHECK(GlideAt(100, 0, 500, 1000) == 100);
    CHECK(GlideAt(100, 1000, 100, 1000) > 150 && GlideAt(100, 1000, 100, 1000) < 200);
    CHECK(GlideAt(900, 5000, 2000, 1000) == 1000 && GlideAt(100, -5000, 2000, 1000) == 0);   // it stops at the ends
    CHECK(!GlideOver(1000, 100) && GlideOver(1000, 4000));
}
