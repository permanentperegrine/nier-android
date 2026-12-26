// The switches of the replay that can change while the game runs, and NX_PERF_TEST=1 (the launcher's "Performance
// test"), which compares them on a player's device in one run: every 4 s another variant, there and back again
// (0 1 1 0), so that a scene which gets heavier or a device which gets warmer weighs on all of them alike.
// The log gets each variant's averages over the busy frames after every round, with what each render pass costs the GPU
// (both variants, nvn_gpu_trail.cpp), and after the first round a profile
// of the replay thread (10 s, variant 1 throughout). Everything here runs on the thread that replays, under the GPU
// lock. NX_PERF_TEST=2 (its "Power test") compares frame rate limits instead, with the battery's power (power_log.cpp).
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "nvn.h"
#include "nvn_vk.h"
#include "platform.h"

namespace nx::nvn {

namespace {

struct Variant {
    const char* name;
    bool trail_split;  // the hang diagnosis cuts the G-buffer pass (nvn_gpu_trail.cpp)
    int early;         // parts queued before the submit's end (frame_early, nvn_frames.cpp)
    bool prime;        // the replay thread alone on the fastest core, the game's render thread on the others
    int shadows;       // NX_SHADOWS; -1: the player's
    bool trim;         // NX_PASS_TRIM
    bool late = false;  // NX_LATE_RESULTS
    bool first = true;  // the replay's thread goes before others (plat::put_thread_first)
    bool hold = false;  // NX_HOLD_FPS
    int cap = 0;       // frames a second at most; 0: the player's
};
constexpr Variant kVariants[] = {
    {"0: one part early, the GPU's results a frame late", false, 1, false, -1, false, true},
    {"1: as 0, the 3D resolution lowered to hold the frame rate", false, 1, false, -1, false, true, true, true},
};
// NX_PERF_TEST=2 ("Power test"): what a frame rate costs in watts. The battery's current follows a change slowly, so
// each runs longer and its first seconds do not count.
constexpr Variant kPower[] = {
    {"60 fps limit", false, 1, false, -1, false, false, true, false, 60},
    {"40 fps limit", false, 1, false, -1, false, false, true, false, 40},
    {"40 fps limit, unused targets skipped", false, 1, false, -1, true, false, true, false, 40},
    {"30 fps limit", false, 1, false, -1, false, false, true, false, 30},
};
constexpr int kMost = int(std::max(std::size(kVariants), std::size(kPower)));
bool power_test() {
    static const bool on = std::getenv("NX_PERF_TEST") && std::getenv("NX_PERF_TEST")[0] == '2';
    return on;
}
const Variant& variant(int k) { return power_test() ? kPower[k] : kVariants[k]; }
int variants() { return power_test() ? int(std::size(kPower)) : int(std::size(kVariants)); }
uint64_t step_ns() { return power_test() ? 12'000'000'000ull : 4'000'000'000ull; }
uint64_t watts_after_ns() { return power_test() ? 4'000'000'000ull : 2'000'000'000ull; }
constexpr uint64_t kSettle = 45;     // frames left out after a change (submits in flight, the dynamic resolution)
constexpr uint64_t kBusyDraws = 600;  // lighter frames run at the frame limit whatever the variant

struct Sums {
    uint64_t frames = 0, period_ns = 0, replay_ns = 0, gpu_ns = 0, gpu_frames = 0, draws = 0, slow = 0, watts_n = 0;
    double watts = 0;
};
Sums g_sums[kMost];
std::atomic<int> g_variant{0};  // written by the replay, read by the game's thread too
uint64_t g_watts_seen = 0;
bool g_busy = false;  // the last submit had kBusyDraws or more
uint64_t g_step = 0, g_step_from = 0, g_step_frames = 0, g_last_begin = 0;
uint64_t g_profile_until = 0;
std::atomic<int64_t> g_game_thread{0};  // the one that submits
bool g_profiled = false;

bool test_on() {
    static const bool on = std::getenv("NX_PERF_TEST") && (std::getenv("NX_PERF_TEST")[0] == '1' || power_test());
    return on;
}

bool counted() { return g_step_frames > kSettle && !g_profile_until; }

void report() {
    log("perf test: after %llu rounds, busy frames only (%llu draws or more):",
        (unsigned long long)(g_step / uint64_t(2 * variants())), (unsigned long long)kBusyDraws);
    for (int k = 0; k < variants(); k++) {
        const Sums& s = g_sums[k];
        if (!s.frames) continue;
        const double n = double(s.frames), ms = double(s.period_ns) / 1e6 / n;
        char watts[32] = "";
        if (s.watts_n) std::snprintf(watts, sizeof watts, ", %.2f W", s.watts / double(s.watts_n));
        log("perf test:   %s: %llu frames, %.2f ms per frame (%.1f fps), %.0f%% over 33.4 ms, replay %.2f ms, GPU %.2f "
            "ms, %.0f draws%s", variant(k).name, (unsigned long long)s.frames, ms, 1000.0 / ms,
            100.0 * double(s.slow) / n, double(s.replay_ns) / 1e6 / n,
            s.gpu_frames ? double(s.gpu_ns) / 1e6 / double(s.gpu_frames) : 0.0, double(s.draws) / n, watts);
    }
    gpu_trail_log_times();
}

// NX_REPLAY_THREAD=2, or the variant: with the replay beside the game, the scheduler left the longer of the two on the
// middle cores for three quarters of the time in the Thor's log (the fastest one went to the game), and the replay took
// 10-15% longer than without the thread. Again now and then: Android moves threads between cpusets.
void place_threads() {
    static const bool set = std::getenv("NX_REPLAY_THREAD") && std::getenv("NX_REPLAY_THREAD")[0] == '2';
    static bool now = false, first = true;  // first: as the thread starts (nvn_worker.cpp)
    static uint64_t submits = 0;
    if (!worker_on()) return;
    if (test_on() && variant(g_variant).first != first) first = !first, plat::put_thread_first(first ? plat::kReplayNice : 0);
    const bool want = test_on() ? variant(g_variant).prime : set;
    if (want == now && !(want && ++submits % 120 == 0)) return;
    now = want;
    plat::place_thread(0, want ? plat::Cores::Fastest : plat::Cores::Fast);
    if (const int64_t game = g_game_thread.load(std::memory_order_relaxed))
        plat::place_thread(game, want ? plat::Cores::Middle : plat::Cores::Fast);
}

}  // namespace

void perf_game_thread() { g_game_thread.store(plat::current_thread_id(), std::memory_order_relaxed); }

bool perf_trail_split() {
    static const bool set = !(std::getenv("NX_GPU_TRAIL_SPLIT") && std::getenv("NX_GPU_TRAIL_SPLIT")[0] == '0');
    return test_on() ? variant(g_variant).trail_split : set;
}

int perf_early_parts() {
    static const int set = std::getenv("NX_EARLY_SUBMIT") ? std::clamp(std::atoi(std::getenv("NX_EARLY_SUBMIT")), 0, 3) : 0;
    return test_on() ? variant(g_variant).early : set;
}

bool perf_late_results() {
    static const bool set = std::getenv("NX_LATE_RESULTS") && std::getenv("NX_LATE_RESULTS")[0] == '1';
    return test_on() && !power_test() ? variant(g_variant).late : set;
}

// The games' dynamic resolution is made to hold the frame rate (nvn_gpu_busy.cpp). The value is the lowest scale in
// percent, for the game's hooks; 0: off.
bool perf_hold_fps() {
    static const bool set = std::getenv("NX_HOLD_FPS") && std::atoi(std::getenv("NX_HOLD_FPS")) > 0;
    return test_on() && !power_test() ? variant(g_variant).hold : set;
}

bool perf_pass_trim() {
    static const bool set = std::getenv("NX_PASS_TRIM") && std::getenv("NX_PASS_TRIM")[0] == '1';
    return test_on() ? variant(g_variant).trim : set;
}

int perf_frame_cap() {
    if (test_on() && variant(g_variant).cap) return variant(g_variant).cap;
    static const int set = [] {  // 30 and 60: the present interval (nvn_queue.cpp, the games' hooks)
        const char* e = std::getenv("NX_FPS_CAP");
        const int v = e ? std::atoi(e) : 0;
        if (v > 30 && v < 60) log("nvn: at most %d frames a second (NX_FPS_CAP)", v);
        return v > 30 && v < 60 ? v : 0;
    }();
    return set;
}

int perf_shadows() {
    static const int set = [] {
        const char* e = std::getenv("NX_SHADOWS");
        return e && (e[0] == '0' || e[0] == '2') ? e[0] - '0' : 1;
    }();
    const int v = test_on() ? variant(g_variant).shadows : -1;
    return v < 0 ? set : v;
}

bool perf_test_on() { return test_on(); }
bool perf_time_passes() { return test_on() && !power_test() && g_variant < 2 && counted(); }

static void step();

void perf_begin_submit() {
    if (test_on()) step();
    place_threads();
}

static void step() {
    const uint64_t now = plat::monotonic_ns();
    if (g_profile_until) {
        if (now < g_profile_until) return;
        g_profile_until = 0, g_step_from = 0;
    }
    if (!g_step_from) g_step_from = now, g_step_frames = 0, g_last_begin = 0;
    if (now - g_step_from >= step_ns()) {
        g_step++, g_step_from = now, g_step_frames = 0, g_last_begin = 0;
        const int count = variants(), at = int(g_step % uint64_t(2 * count));
        g_variant = at < count ? at : 2 * count - 1 - at;
        if (at == 0) {
            report();
            // The profile waits until some of it was busy.
            if (!g_profiled && !power_test() && g_step >= uint64_t(2 * count) && g_sums[1].frames >= 120) {
                g_profiled = true, g_variant = 1, g_profile_until = now + 12'000'000'000ull;
                const int64_t tid = plat::current_thread_id();
                uint64_t lo = 0, hi = 0;
                plat::thread_stack(lo, hi);
                std::thread([=] { plat::profile_log(tid, lo, hi, 10); }).detach();
            }
        }
    }
    g_step_frames++;
}

void perf_end_submit(uint64_t draws, uint64_t replay_ns) {
    if (!test_on()) return;
    const uint64_t now = plat::monotonic_ns(), period = g_last_begin ? now - g_last_begin : 0;
    g_last_begin = now;
    g_busy = draws >= kBusyDraws;
    if (!counted() || !g_busy || !period || period > 250'000'000) return;  // a load is not a frame
    Sums& s = g_sums[g_variant];
    s.frames++, s.period_ns += period, s.replay_ns += replay_ns, s.draws += draws, s.slow += period > 33'400'000;
    uint64_t samples = 0;
    const double watts = plat::battery_watts(samples);
    if (samples == g_watts_seen) return;
    if (now - g_step_from > watts_after_ns()) s.watts += watts, s.watts_n++;
    g_watts_seen = samples;
}

void perf_gpu_time(uint64_t ns) {
    if (!test_on() || !counted() || !g_busy) return;
    Sums& s = g_sums[g_variant];
    s.gpu_ns += ns, s.gpu_frames++;
}

}  // namespace nx::nvn
