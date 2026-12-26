// The switches of the replay that can change while the game runs, and NX_PERF_TEST=1 (the launcher's "Performance
// test"), which compares them on a player's device in one run: every 8 s another variant, there and back again
// (0 1 2 2 1 0), so that a scene which gets heavier or a device which gets warmer weighs on all of them alike.
// The log gets each variant's averages over the busy frames after every round, with what each render pass costs the GPU
// (variants 0 and 1, nvn_gpu_trail.cpp), and after the first round a profile
// of the replay thread (10 s, variant 1 throughout). Everything here runs on the thread that replays, under the GPU
// lock. NX_PERF_TEST=2 (its "Power test") compares frame rate limits instead, with the battery's power (power_log.cpp);
// 3, its "Flicker test", is nvn_flicker_test.cpp.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

#include "nvn.h"
#include "nvn_copy_threads.h"
#include "nvn_flicker_test.h"
#include "nvn_setting_history.h"
#include "nvn_skip_hidden.h"
#include "nvn_vk.h"
#include "platform.h"

namespace nx::nvn {

namespace {

struct Variant {
    const char* name;
    bool trail_split;  // the hang diagnosis cuts the G-buffer pass (nvn_gpu_trail.cpp)
    int early;         // parts queued before the submit's end (frame_early, nvn_frames.cpp)
    bool prime;        // the fastest core left to the replay thread
    int shadows;       // NX_SHADOWS; -1: the player's
    bool trim;         // NX_PASS_TRIM
    bool late = false;  // NX_LATE_RESULTS
    bool first = true;  // the replay's thread goes before others (plat::put_thread_first)
    bool hold = false;  // NX_HOLD_FPS
    int cap = 0;       // frames a second at most; 0: the player's
    bool keep = false;  // NX_KEEP_UPLOADS
    bool lazy = false;  // NX_LAZY_COPIES
    int map_rate = 0;   // NX_MAP_RATE; 0: the player's
    bool trusted = false;  // NX_KEEP_UPLOADS=2
    int hints = 100;   // of a frame's work reported to the system, which sets the clocks by it (perf_hint.cpp); 0: none
    int skip = 0;       // NX_SKIP_HIDDEN
    bool clears = false;     // NX_CLEARS_V2
    bool trail_off = false;  // no hang diagnosis at all: no marks, no cuts
};
constexpr Variant kVariants[] = {
    {"0: early start, late results, the fastest core for the replay, 3D resolution lowered, geometry kept and checked every fourth frame", true, 1, true, -1, false, true, true, true, 0, true, false, 0, true},
    {"1: as 0, hidden objects left out one by one", true, 1, true, -1, false, true, true, true, 0, true, false, 0, true, 100, 1},
    {"2: as 1, in the shadow maps too", true, 1, true, -1, false, true, true, true, 0, true, false, 0, true, 100, 2},
    {"3: as 2, clears joined with the passes after them", true, 1, true, -1, false, true, true, true, 0, true, false, 0, true, 100, 2, true},
    {"4: as 3, without the hang diagnosis", false, 1, true, -1, false, true, true, true, 0, true, false, 0, true, 100, 2, true, true},
};
// NX_PERF_TEST=2 ("Power test"): what a frame rate costs in watts. The battery's current follows a change slowly, so
// each runs longer and its first seconds do not count. The other speed settings stay the player's.
constexpr Variant kPower[] = {
    {"60 fps limit", true, 1, true, -1, false, false, true, false, 60},
    {"60 fps limit, nearby shadows only", true, 1, true, 2, false, false, true, false, 60},
    {"40 fps limit", true, 1, true, -1, false, false, true, false, 40},
    {"40 fps limit, nearby shadows only", true, 1, true, 2, false, false, true, false, 40},
};
constexpr int kMost = int(std::max(std::size(kVariants), std::size(kPower)));
bool power_test() {
    static const bool on = std::getenv("NX_PERF_TEST") && std::getenv("NX_PERF_TEST")[0] == '2';
    return on;
}
const Variant& variant(int k) { return power_test() ? kPower[k] : kVariants[k]; }
int variants() { return power_test() ? int(std::size(kPower)) : int(std::size(kVariants)); }
uint64_t step_ns() { return power_test() ? 12'000'000'000ull : 8'000'000'000ull; }
uint64_t watts_after_ns() { return power_test() ? 4'000'000'000ull : 3'000'000'000ull; }
constexpr uint64_t kSettle = 45;     // frames left out after a change (submits in flight, the dynamic resolution)
constexpr uint64_t kBusyDraws = 600;  // lighter frames run at the frame limit whatever the variant

struct Sums {
    uint64_t frames = 0, period_ns = 0, replay_ns = 0, gpu_ns = 0, gpu_frames = 0, draws = 0, slow = 0, watts_n = 0;
    double watts = 0, clocks[3] = {};  // clocks: MHz, summed over the samples of watts
};
Sums g_sums[kMost];
std::atomic<int> g_variant{0};  // written by the replay, read by the game's thread too
SettingHistory& g_history = *new SettingHistory;  // of g_variant
uint64_t g_watts_seen = 0;
bool g_busy = false;  // the last submit had kBusyDraws or more, with those left out
uint64_t g_step = 0, g_step_from = 0, g_step_frames = 0, g_last_begin = 0;
uint64_t g_profile_until = 0;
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
        char watts[96] = "";
        if (const double w = double(s.watts_n); w > 0)
            std::snprintf(watts, sizeof watts, ", %.2f W, CPU at %.0f/%.0f/%.0f MHz", s.watts / w, s.clocks[0] / w, s.clocks[1] / w, s.clocks[2] / w);
        log("perf test:   %s: %llu frames, %.2f ms per frame (%.1f fps), %.0f%% over 33.4 ms, replay %.2f ms, GPU %.2f "
            "ms, %.0f draws%s", variant(k).name, (unsigned long long)s.frames, ms, 1000.0 / ms,
            100.0 * double(s.slow) / n, double(s.replay_ns) / 1e6 / n,
            s.gpu_frames ? double(s.gpu_ns) / 1e6 / double(s.gpu_frames) : 0.0, double(s.draws) / n, watts);
    }
    gpu_trail_log_times();
}

// NX_REPLAY_THREAD=2, or the variant: the fastest core left to the replay (plat::leave_fastest_core_to), which may still run
// on the others. Build 39 pinned the replay to that core and moved only the game's submitting thread: slower (THOR-2612.md),
// as the game's other threads still interrupted it there and it had nowhere to go. Done by a thread of its own: it goes
// through every thread of the process.
std::mutex& g_core_lock = *new std::mutex;
std::condition_variable& g_core_cv = *new std::condition_variable;
bool g_core_wanted = false;  // under the lock

void core_loop(int64_t replay) {
    plat::set_thread_name("nvn cores");
    bool had = false;
    std::unique_lock lk(g_core_lock);
    for (;;) {
        const bool want = g_core_wanted;
        lk.unlock();
        if (want || had) plat::leave_fastest_core_to(replay, want);
        had = want;
        lk.lock();
        const auto changed = [&] { return g_core_wanted != had; };
        if (want) g_core_cv.wait_for(lk, std::chrono::seconds(5), changed);  // threads made since
        else g_core_cv.wait(lk, changed);
    }
}

void place_threads() {
    static const bool set = std::getenv("NX_REPLAY_THREAD") && std::getenv("NX_REPLAY_THREAD")[0] == '2';
    static bool now = false, first = true;  // first: as the thread starts (nvn_worker.cpp)
    if (!worker_on()) return;
    if (test_on() && variant(g_variant).first != first) first = !first, plat::put_thread_first(first ? plat::kReplayNice : 0);
    const bool want = test_on() && !power_test() ? variant(g_variant).prime : set;
    if (want == now) return;
    now = want;
    {
        std::lock_guard lk(g_core_lock);
        g_core_wanted = want;
    }
    static bool started = false;
    if (!started) started = true, std::thread(core_loop, plat::current_thread_id()).detach();
    else g_core_cv.notify_one();
}

}  // namespace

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

// The games' dynamic resolution is made to hold the frame rate (nvn_gpu_busy.cpp). 0: off. How far
// down it may go is the game's own setting (NieR: NX_NIER_MIN_SCALE).
bool perf_hold_fps() {
    static const bool set = std::getenv("NX_HOLD_FPS") && std::atoi(std::getenv("NX_HOLD_FPS")) > 0;
    return test_on() && !power_test() ? variant(g_variant).hold : set;
}

bool perf_keep_uploads() {
    static const bool set = std::getenv("NX_KEEP_UPLOADS") && std::strchr("12", std::getenv("NX_KEEP_UPLOADS")[0]) && *std::getenv("NX_KEEP_UPLOADS");
    return test_on() && !power_test() ? variant(g_variant).keep : set;
}

bool perf_keep_trusted() {
    static const bool set = std::getenv("NX_KEEP_UPLOADS") && std::getenv("NX_KEEP_UPLOADS")[0] == '2';
    return test_on() && !power_test() ? variant(g_variant).trusted : set;
}

int perf_skip_hidden() {
    // NX_PERF_TEST=4 and NX_ZERO_DRAWS put their own queries around the same draws.
    static const int set = [] {
        const char *e = std::getenv("NX_SKIP_HIDDEN"), *test = std::getenv("NX_PERF_TEST");
        if (!e || (e[0] != '1' && e[0] != '2') || std::getenv("NX_ZERO_DRAWS") || (test && (test[0] == '3' || test[0] == '4'))) return 0;
        return e[0] - '0';
    }();
    return test_on() && !power_test() ? variant(g_variant).skip : set;
}

bool perf_clears_v2() {
    static const bool set = std::getenv("NX_CLEARS_V2") && std::getenv("NX_CLEARS_V2")[0] == '1';
    return test_on() && !power_test() ? variant(g_variant).clears : set;
}

bool perf_trail_off() { return test_on() && !power_test() && variant(g_variant).trail_off; }

int perf_map_rate() {
    static const int set = std::getenv("NX_MAP_RATE") ? std::clamp(std::atoi(std::getenv("NX_MAP_RATE")), 5, 60) : 60;
    const int v = test_on() && !power_test() ? variant(g_variant).map_rate : 0;
    return v ? v : set;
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

// NX_PERF_TEST, 0: none of the tests. From any thread.
int perf_test_mode() {
    static const int mode = std::getenv("NX_PERF_TEST") ? std::atoi(std::getenv("NX_PERF_TEST")) : 0;
    return mode;
}

// For a mark of the player's (games/nier/live.cpp), from any thread: what was on before `at` and until now, a line each.
void perf_log_settings(const char* prefix, uint64_t at, uint64_t before_ns) {
    if (!test_on()) return;
    const uint64_t now = plat::monotonic_ns();
    const auto seconds = [&](uint64_t t) { return (double(t) - double(at)) / 1e9; };
    for (const SettingHistory::Span& s : g_history.between(at > before_ns ? at - before_ns : 0, now))
        log("%s: %+.1f to %+.1f s: %s test, %s", prefix, seconds(s.from), seconds(s.to), power_test() ? "power" : "speed",
            variant(s.setting).name);
}
bool perf_time_passes() { return test_on() && !power_test() && g_variant == 2 && counted(); }

static void step();

void perf_begin_submit() {
    if (test_on()) step(), g_history.note(g_variant, plat::monotonic_ns());
    flicker_begin_submit(frame_recording_serial());  // NX_PERF_TEST=3
    place_threads();
    if (test_on() && !power_test()) plat::perf_hint_share(variant(g_variant).hints);
    static const bool lazy = std::getenv("NX_LAZY_COPIES") && std::getenv("NX_LAZY_COPIES")[0] == '1';
    copy_lazy(test_on() && !power_test() ? variant(g_variant).lazy : lazy);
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
    g_busy = draws + skip_left_out() >= kBusyDraws;
    if (!counted() || !g_busy || !period || period > 250'000'000) return;  // a load is not a frame
    Sums& s = g_sums[g_variant];
    s.frames++, s.period_ns += period, s.replay_ns += replay_ns, s.draws += draws, s.slow += period > 33'400'000;
    uint64_t samples = 0;
    const double watts = plat::battery_watts(samples);
    if (samples == g_watts_seen) return;
    if (now - g_step_from > watts_after_ns()) {
        s.watts += watts, s.watts_n++;
        for (int k = 0; k < 3; k++) s.clocks[k] += plat::cpu_clock(k);
    }
    g_watts_seen = samples;
}

void perf_gpu_time(uint64_t ns) {
    if (!test_on() || !counted() || !g_busy) return;
    Sums& s = g_sums[g_variant];
    s.gpu_ns += ns, s.gpu_frames++;
}

}  // namespace nx::nvn
