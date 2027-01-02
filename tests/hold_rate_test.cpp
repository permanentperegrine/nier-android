// Where NieR's own rule takes its 3D resolution with the GPU times it is told (nvn_hold_rate.h):
//   g++ -std=c++20 -Iruntime/src/nvn tests/hold_rate_test.cpp
#include <cmath>
#include <cstdio>
#include <deque>
#include <random>

#include "nvn_hold_rate.h"

using namespace nx::nvn;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

// main+9bf3e0 of 1.0.3.
struct Engine {
    float scale = 1, before = 0;
    int long_ones = 0;
    void frame(float ms, float least) {
        float to = scale;
        if (ms > 45) {
            if (++long_ones >= 2) long_ones = 2, to -= 0.07f, before = 0;
        } else {
            long_ones = 0;
            if (ms > 32.01f) {
                to -= 0.01f, before = 0;
            } else {
                const float next = before > 0 ? 2 * ms - before : ms;
                before = ms;
                if (next > 32.01f) to -= 0.01f;
                else if (next < 30) to += 0.01f;
            }
        }
        scale = std::clamp(to, least, 1.0f);
    }
};

// ms: the GPU's that no resolution changes, what the full one adds, the replay's; and the GPU's more for 12 frames of every 60.
struct Place { double fixed, pixels, replay, burst = 0; };
enum class Told { Before, Counters, Direct };    // before: nanoseconds for ticks; counters: what the replay writes; direct: the average
struct Seen { double scale, least, most, fps, gpu; int changes; };

static Seen play(const Place& p, Told how, double wanted = 1000.0 / 60, double reserve = 0, double start = 1.0, int frames = 1800, double screen = 0) {
    Engine e;
    HoldRate hold;
    e.scale = float(start);
    std::mt19937 rng(3);
    std::normal_distribution<double> gpu_noise(0, 0.3), replay_noise(0, 1.0);
    std::deque<double> late(3, 0.0);  // a frame's GPU time is known some frames later
    double gpu = 0, replay = 0, frame = 0, sum = 0, time = 0, gpus = 0, least = 9, most = 0, last = 0;
    int n = 0, changes = 0;
    for (int k = 0; k < frames; k++) {
        const double g = p.fixed + p.pixels * e.scale * e.scale + gpu_noise(rng) + (k % 60 < 12 ? p.burst : 0),
                     r = std::max(p.replay + replay_noise(rng), 0.5);
        const double took = std::max({wanted, screen, g + 0.5 + reserve, r + 1});
        late.push_back(g);
        const double known = late.front();
        late.pop_front();
        double told = 20;
        if (known > 0) {
            gpu = gpu ? 0.6 * gpu + 0.4 * known : known, replay = replay ? 0.6 * replay + 0.4 * r : r;
            frame = frame ? 0.9 * frame + 0.1 * took : took;
            told = how == Told::Before ? gpu * stretch_for(gpu, replay, frame, wanted) * 625 / 384
                                       : hold.told(gpu, replay, frame, wanted, reserve);
            if (how != Told::Direct) told *= r / replay;
        }
        e.frame(float(told), 0.7f);
        if (k < 300) { last = e.scale; continue; }
        n++, sum += e.scale, time += took, gpus += g, changes += e.scale != last, last = e.scale;
        least = std::min<double>(least, e.scale), most = std::max<double>(most, e.scale);
    }
    return {sum / n, least, most, 1000 * n / time, gpus / n, changes};
}

static Seen show(const char* what, const Seen& s) {
    std::printf("   %-38s scale %.2f (%.2f to %.2f, %d changes), %.1f fps, GPU %.1f ms\n", what, s.scale, s.least, s.most, s.changes, s.fps, s.gpu);
    return s;
}

int main() {
    check(ns_to_ticks(1'000'000'000) == 614'400'000, "a second is 614.4 million ticks");
    check(std::abs((long long)ticks_to_ns(ns_to_ticks(123'456'789'012'345)) - 123'456'789'012'345) <= 2, "and back");

    const Place normal{9.3, 5.4, 9}, light{5, 4, 5}, heavy{13.5, 5.4, 10}, replay_bound{11, 5.4, 15.5};
    Seen s = show("normal, as it was", play(normal, Told::Before));
    check(s.scale < 0.72, "told 1.63 times too much, it goes to the floor at a steady 60 (the fault)");
    show("normal, counters", play(normal, Told::Counters));
    s = show("normal, direct", play(normal, Told::Direct));
    check(s.scale > 0.9 && s.fps > 59.9 && s.changes < 30, "normal play: nearly the full resolution, at 60, and it keeps still");
    s = show("normal, from the floor", play(normal, Told::Direct, 1000.0 / 60, 0, 0.7));
    check(s.scale > 0.9 && s.fps > 59.9, "it climbs back from the floor");
    show("light, as it was", play(light, Told::Before));
    s = show("light, direct", play(light, Told::Direct));
    check(s.least > 0.99, "a light place: the full resolution");
    show("heavy, counters", play(heavy, Told::Counters));
    s = show("heavy, direct", play(heavy, Told::Direct));
    check(s.scale < 0.8 && s.fps > 59.5, "a heavy place: lowered, and the rate is held");
    s = show("heavy, from the floor", play(heavy, Told::Direct, 1000.0 / 60, 0, 0.7));
    check(s.fps > 59.5, "and from the floor");
    const Place running{9.3, 5.4, 9, 3};
    const Seen was = show("running, as it was", play(running, Told::Before));
    s = show("running, direct", play(running, Told::Direct, 1000.0 / 60, 0, 0.7));
    check(s.fps > was.fps - 0.3, "running, with heavier moments: no frames are lost for more pixels");
    s = show("running in a lighter place", play({7, 5, 8, 3}, Told::Direct, 1000.0 / 60, 0, 0.7));
    check(s.scale > 0.85 && s.fps > 59.9, "and where they fit, it climbs");
    s = show("the replay is slower", play(replay_bound, Told::Direct));
    check(s.scale > 0.8, "fewer pixels do not help there, so they stay");
    s = show("normal, with frame generation", play(normal, Told::Direct, 1000.0 / 60, 2.1 + kMadeMargin));
    check(s.gpu + 2.1 + 0.5 < 16.67, "room is left for a made-up picture");
    // The Thor's 120 Hz screen has 118, so the game runs at 58.9 and holds that (the log of 2 January).
    s = show("the same at 58.9 fps", play({6.7, 7, 9}, Told::Direct, 1000.0 / 60, 2.1 + kMadeMargin, 0.85, 1800, 16.98));
    check(s.scale > 0.84 && s.fps > 58.8, "a rate that the screen sets is held: the resolution stays");
    s = show("30 fps", play({16, 10, 20}, Told::Direct, 1000.0 / 30));
    check(s.least > 0.99, "at 30 fps there is time for all of it");
    s = show("always at the floor", [] {
        Engine e;
        for (int k = 0; k < 60; k++) e.frame(float(12 * stretch_to_floor(12)), 0.7f);
        return Seen{e.scale, e.scale, e.scale, 60, 12, 0};
    }());
    check(s.scale < 0.701, "NX_HOLD_FPS=2 stays there");
    s = show("a floor of 100%", [] {
        Engine e;
        e.scale = 0.5f;
        for (int k = 0; k < 60; k++) e.frame(float(kFullTold), 0.8333f);
        return Seen{e.scale, e.scale, e.scale, 60, 20, 0};
    }());
    check(s.scale > 0.999, "the full resolution within a second, from 50%, and it stays");
    std::printf(g_failed ? "%d failed\n" : "all ok\n", g_failed);
    return g_failed != 0;
}
