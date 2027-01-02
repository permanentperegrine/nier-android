// The times that a picture is asked for on a screen with several refreshes for each (nvn_even_pacing.h):
//   g++ -std=c++20 -Iruntime/include -Iruntime/src/nvn tests/even_pacing_test.cpp runtime/src/nvn/nvn_even_pacing.cpp
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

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

// NX_FRAME_GEN: a made-up picture before each of the game's, each for a refresh of its own, FIFO, six images. The GPU finishes the
// frame `gpu_ms` after it is handed over, the made-up one just before it.
struct Pairs {
    double wrong, wait_ms, fps;  // refreshes that a picture was on the screen: the share of other numbers than meant
};
static Pairs pairs(double hz, double told_hz, double fps, double jitter_ms, double gpu_ms, double hitch_ms, bool slots_on = true) {
    PairSlots slots;
    const double refresh = 1e9 / hz, period = 1e9 / fps;
    slots.refresh(uint64_t(1e9 / told_hz));
    std::mt19937 rng(11);
    std::normal_distribution<double> late(0, jitter_ms * 1e6);
    struct Shown { double at; uint64_t meant; };
    std::vector<Shown> all;
    const int n = int(std::lround(hz / fps)), k0 = n / 2;
    double start = 5e9, last = 5e9, wait = 0;
    size_t told = 0;
    int wrong = 0, count = 0;
    const int kFrames = 8000;
    double begun = 0;
    for (int k = 0; k < kFrames; k++, start += period) {
        if (hitch_ms && k % 500 == 499) start += hitch_ms * 1e6;
        if (k == 1000) begun = start;
        double queued = start + 10e6 + late(rng);
        if (all.size() >= 5)  // an image is free
            if (const double free = all[all.size() - 5].at; free > queued) start += free - queued, queued = free;
        for (; told < all.size() && all[told].at + 5e6 < queued; told++) slots.shown(uint64_t(all[told].at), all[told].meant);
        PairSlots::Times t = slots.next(uint64_t(queued), uint64_t(period), true);
        if (!slots_on) t = {};
        start += double(t.shift);
        const double gpu = queued + gpu_ms * 1e6 + std::abs(late(rng)) / 2;
        const double before = last;
        for (int made = 1; made >= 0; made--) {
            const double from = std::max(gpu - (made ? 0.3e6 : 0), double(made ? t.between : t.picture));
            const double at = std::max(std::ceil(from / refresh), std::round(last / refresh) + 1) * refresh;
            if (k > 1000 && k % 500 > 30 && k % 500 != 499) {
                // The made-up one ends the stay of the game's last picture.
                wrong += std::lround((at - last) / refresh) != (made ? k0 : n - k0), count++;
                wait = std::max(wait, at - queued);
            }
            last = at;
            all.push_back({at, made ? t.between_at : t.picture_at});
        }
        (void)before;
    }
    return {double(wrong) / count, wait / 1e6, (kFrames - 1000) / ((start - begun) / 1e9)};
}

static void pairs_check() {
    struct { double hz, told, fps, jitter, gpu, hitch, most; const char* what; } const c[] = {
        {120.03, 120, 60, 1.0, 9, 0, 0.03, "60 to 120: each picture for one refresh"},
        {119.88, 120, 60, 1.0, 9, 0, 0.03, "with a slower screen"},
        {120.4, 120, 60, 1.0, 9, 0, 0.03, "with a faster one"},
        {120.03, 120, 60, 1.0, 14, 0, 0.03, "with a GPU that needs long"},
        {120.03, 120, 60, 1.8, 9, 31, 0.05, "with frames that took long, and less even ones"},
        {120.03, 120, 30, 1.0, 14, 0, 0.03, "30 fps: two refreshes each"},
        {120.03, 120, 40, 1.0, 14, 0, 0.03, "40 fps: one and two"},
    };
    for (const auto& x : c) {
        const Pairs without = pairs(x.hz, x.told, x.fps, x.jitter, x.gpu, x.hitch, false);
        const Pairs p = pairs(x.hz, x.told, x.fps, x.jitter, x.gpu, x.hitch);
        std::printf("   uneven %.1f%% (%.1f%% unasked), longest wait %.0f ms, %.2f fps\n", 100 * p.wrong, 100 * without.wrong, p.wait_ms, p.fps);
        check(p.wrong < x.most && p.wait_ms < 60 && p.fps > x.fps * (x.hitch ? 0.98 : 0.995), x.what);
    }
}

int main() {
    pairs_check();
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
    s.refresh(16'666'666);
    check(s.next(1'000'000'000, 25'000'000, 0) == 0, "nor for 40 fps at 60 Hz");
    bool fit = true;
    const struct { double hz, fps; int n; } fits[] = {{60, 60, 1}, {60, 40, 1}, {59.9, 40, 1}, {60.1, 40, 1}, {60, 30, 2}, {90, 60, 1}, {90, 40, 2}, {90, 30, 3},
        {120, 60, 2}, {119.5, 60, 2}, {120.5, 60, 2}, {120, 40, 3}, {120, 30, 4}};
    for (const auto& f : fits) fit &= refreshes_in(uint64_t(1e9 / f.fps), uint64_t(1e9 / f.hz)) == uint64_t(f.n);
    check(fit, "as many refreshes as fit in a frame");
    return g_failed != 0;
}
