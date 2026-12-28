// The times that a picture is asked for on a screen with several refreshes for each (nvn_even_pacing.h):
//   g++ -std=c++20 -Iruntime/include -Iruntime/src/nvn tests/even_pacing_test.cpp runtime/src/nvn/nvn_even_pacing.cpp
#include <cmath>
#include <cstdio>
#include <random>

#include "nvn_even_pacing.h"

namespace nx {
void log(const char*, ...) {}
}  // namespace nx
using namespace nx::nvn;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

// The share of pictures that stay for another number of refreshes than `each`. Shown at the first refresh at which it is finished,
// asked for, and the one before had its turn. The longest wait from being queued to being shown, in *wait.
static double uneven(double hz, double fps, int each, double hitch_ms, double* wait, bool slots_on = true) {
    ScreenSlots slots;
    const double refresh = 1e9 / hz, period = 1e9 / fps;
    slots.refresh(uint64_t(refresh));
    std::mt19937 rng(7);
    std::normal_distribution<double> late(0, 1.8e6);
    double start = 5e9, last = 5e9, gap[4] = {};
    int wrong = 0, n = 0;
    *wait = 0;
    for (int k = 0; k < 6000; k++, start += period) {
        if (hitch_ms && k % 500 == 499) start += hitch_ms * 1e6;
        double queued = start + 10e6 + late(rng);
        // Of four images one is free once the picture before the last came on the screen; the game's next frame is that much later.
        if (const double free = gap[(k + 2) % 4]; free > queued) start += free - queued, queued = free;
        const double done = queued + 5e6;
        double from = done;
        if (slots_on)
            if (const uint64_t t = slots.next(uint64_t(queued), uint64_t(period), 10'000'000)) from = std::max(from, double(t));
        double at = std::max(std::ceil(from / refresh), std::round(last / refresh) + 1) * refresh;
        const int held = int(std::lround((at - last) / refresh));
        if (k > 20 && k % 500 > 10 && k % 500 != 499) wrong += held != each, n++, *wait = std::max(*wait, at - queued);
        last = at;
        if (k >= 4) slots.shown(uint64_t(gap[k % 4]));  // told some pictures later
        gap[k % 4] = at;
    }
    return double(wrong) / n;
}

int main() {
    double wait = 0;
    const double without = uneven(120.03, 60, 2, 0, &wait, false), with = uneven(120.03, 60, 2, 0, &wait);
    std::printf("120 Hz: uneven %.1f%% without, %.1f%% with, the longest wait %.0f ms\n", 100 * without, 100 * with, wait / 1e6);
    check(without > 0.1 && with < 0.02, "60 fps at 120 Hz: two refreshes each");
    check(wait < 45e6, "and none waits long");
    check(uneven(119.9, 60, 2, 0, &wait) < 0.02 && wait < 45e6, "with a slower screen too");
    check(uneven(120, 60, 2, 31, &wait) < 0.03 && wait < 45e6, "and after frames that took long");
    check(uneven(120, 40, 3, 0, &wait) < 0.02, "40 fps at 120 Hz: three");
    ScreenSlots s;
    check(s.next(1'000'000'000, 16'666'667, 0) == 0, "nothing asked for before the screen is known");
    s.refresh(16'666'667), s.shown(1'000'000'000);
    check(s.next(1'000'000'000, 16'666'667, 0) == 0, "nor with one refresh a picture");
    return g_failed != 0;
}
