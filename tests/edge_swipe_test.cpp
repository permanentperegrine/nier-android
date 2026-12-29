// The swipes from the right and the top edge (edge_swipe.h) and the touches there that are none.
#include <cstdio>
#include <cstdlib>

#include "edge_swipe.h"

using nx::plat::EdgeSwipe;

static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("failed: %s\n", what);
    std::exit(1);
}

int main() {
    constexpr uint64_t ms = 1'000'000;
    const float w = 2340, h = 1080;
    EdgeSwipe s;
    check(!s.down(0, 2200, 500, w, h, 0), "not at the edge");
    check(s.move(0, 1000, 500, 10 * ms) == EdgeSwipe::kNotOurs, "nor later");

    check(s.down(3, 2330, 500, w, h, 0), "at the edge");
    check(!s.down(4, 2330, 800, w, h, 0), "one finger at a time");
    check(s.move(4, 1000, 800, 10 * ms) == EdgeSwipe::kNotOurs, "the other one is the game's");
    check(s.move(3, 2280, 505, 30 * ms) == EdgeSwipe::kWaiting, "on its way");
    check(s.move(3, 2200, 520, 60 * ms) == EdgeSwipe::kSwipe, "far enough");
    check(s.move(3, 1500, 520, 900 * ms) == EdgeSwipe::kWaiting, "opens once, and the rest is not the game's");
    s.up(3);
    check(s.move(3, 1500, 520, 910 * ms) == EdgeSwipe::kNotOurs, "over");

    check(s.down(0, 2330, 500, w, h, 0), "again");
    check(s.move(0, 2300, 600, 50 * ms) == EdgeSwipe::kOrdinary, "along the edge");
    check(s.move(0, 2000, 600, 60 * ms) == EdgeSwipe::kNotOurs, "stays the game's");
    check(s.down(0, 2330, 500, w, h, 0), "again");
    check(s.move(0, 2325, 500, 500 * ms) == EdgeSwipe::kOrdinary, "a thumb that rests there");

    EdgeSwipe t(EdgeSwipe::kTop);
    check(!t.down(0, 1000, 200, w, h, 0), "not at the top");
    check(!t.down(0, 2330, 500, w, h, 0), "the right edge is not the top");
    check(t.down(1, 1000, 5, w, h, 0), "at the top");
    check(t.move(1, 1010, 60, 30 * ms) == EdgeSwipe::kWaiting, "on its way down");
    check(t.move(1, 1020, 140, 60 * ms) == EdgeSwipe::kSwipe, "far enough down");
    t.up(1);
    check(t.down(1, 1000, 5, w, h, 0), "at the top again");
    check(t.move(1, 1200, 10, 50 * ms) == EdgeSwipe::kOrdinary, "along the top");
    std::printf("edge swipe: ok\n");
}
