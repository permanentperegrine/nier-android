// When frame generation pauses for the game's frame rate, and when it comes back (nvn_framegen_budget.h):
//   g++ -std=c++20 -Iruntime/src/nvn tests/framegen_budget_test.cpp
#include <cstdio>
#include <random>

#include "nvn_framegen_budget.h"

using namespace nx::nvn;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

struct World {
    FramegenBudget budget;
    std::mt19937 rng{5};
    double now = 1e9, step = 16.6667, stretch = 1.0;  // stretch: the GPU's clock is lower while there is little to do
    struct Seen { double fps, on; int turns; };
    // `gpu` and `extra` ms of work; the game runs at 60 or as fast as the two allow.
    Seen play(double seconds, double gpu, double extra, double hitch_every = 0) {
        std::normal_distribution<double> noise(0, 0.6);
        const double from = now, until = now + seconds * 1e9;
        double on = 0, hitch = now + hitch_every * 1e9;
        int frames = 0, turns = 0;
        while (now < until) {
            const bool made = budget.on();
            const double work = std::max(gpu + noise(rng), 1.0);
            double took = std::max(step, work + (made ? extra + 0.5 : 0) + 0.5);
            if (hitch_every && now > hitch) took += 45, hitch += hitch_every * 1e9;
            now += took * 1e6, frames++, on += made;
            turns += budget.frame(uint64_t(now), 16'666'667, {made ? work : work * stretch, 8, extra + 0.5, 1});
        }
        return {frames / ((now - from) / 1e9), on / frames, turns};
    }
};

int main() {
    {
        World w;
        auto s = w.play(60, 9, 3);
        check(s.on == 1 && s.turns == 0, "room for it: always there");
        s = w.play(60, 9, 3, 2);
        check(s.on == 1, "single long frames do not pause it");
    }
    {
        World w;
        auto s = w.play(1.5, 15, 5);
        check(s.turns == 1, "too heavy: paused within a second and a half");
        s = w.play(300, 15, 5);
        std::printf("   %.1f fps, there for %.1f%% of the time, %d changes in 5 minutes\n", s.fps, 100 * s.on, s.turns);
        check(s.fps > 59.5 && s.turns <= 14, "and the game keeps its rate from then on, with few trials");
        s = w.play(8, 9, 3);
        check(w.budget.on(), "a light place: there again within 8 seconds");
        s = w.play(20, 9, 3);
        check(s.on == 1, "and stays");
    }
    {
        World w;  // a fight every 10 seconds
        double fps = 60;
        int turns = 0;
        for (int k = 0; k < 20; k++) {
            auto a = w.play(10, 9, 4), b = w.play(10, 14.5, 4);
            fps = std::min(fps, b.fps), turns += a.turns + b.turns;
        }
        std::printf("   %.1f fps in the worst fight, %d changes in 20 fights\n", fps, turns);
        check(fps > 58 && turns <= 45, "fights and quiet in turn: one change each");
    }
    {
        World w;  // a screen of 117.9 Hz, as the Thor's is
        w.step = 16.96;
        auto s = w.play(60, 9, 3);
        check(s.on == 1, "a screen a little slower than it says is not a slow game");
        w.play(3, 15, 5);
        check(!w.budget.on(), "and a slow game is seen there");
        w.play(8, 12.5, 2.2);
        check(w.budget.on(), "and the room after it");
    }
    {
        World w;  // the clock follows the load, so the room never shows
        w.play(2, 15, 5), w.stretch = 1.6;
        auto s = w.play(60, 9, 3);
        check(w.budget.on() && s.on > 0.4, "a GPU that saves power: found by trying");
    }
    return g_failed != 0;
}
