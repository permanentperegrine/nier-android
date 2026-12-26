// The switches of the replay that can change while the game runs, and NX_PERF_TEST=1 (the launcher's "Performance
// test"), which compares them on a player's device in one run: every 4 s another variant, there and back again
// (0 1 ... 6 6 ... 1 0), so that a scene which gets heavier or a device which gets warmer weighs on all of them alike.
// The log gets each variant's averages over the busy frames after every round, with what each render pass costs the GPU
// (variant 1, nvn_gpu_trail.cpp), and after the first round a profile
// of the replay thread (10 s, variant 2 throughout). Everything here runs on the thread that replays, under the GPU
// lock.
#include <algorithm>
#include <atomic>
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
};
constexpr Variant kVariants[] = {
    {"0: passes cut for the hang diagnosis", true, 0, false, -1},
    {"1: passes whole", false, 0, false, -1},
    {"2: passes whole, one part queued early", false, 1, false, -1},
    {"3: passes whole, two parts queued early", false, 2, false, -1},
    {"4: as 3, the replay on the fastest core", false, 2, true, -1},
    {"5: as 3, nearby shadows only", false, 2, false, 2},
    {"6: as 3, no shadows", false, 2, false, 0},
};
constexpr int kCount = int(std::size(kVariants));
constexpr uint64_t kStepNs = 4'000'000'000ull;
constexpr uint64_t kSettle = 45;     // frames left out after a change (submits in flight, the dynamic resolution)
constexpr uint64_t kBusyDraws = 600;  // lighter frames run at the frame limit whatever the variant

struct Sums {
    uint64_t frames = 0, period_ns = 0, replay_ns = 0, gpu_ns = 0, gpu_frames = 0, draws = 0, slow = 0;
};
Sums g_sums[kCount];
int g_variant = 0;
uint64_t g_step = 0, g_step_from = 0, g_step_frames = 0, g_last_begin = 0;
uint64_t g_profile_until = 0;
std::atomic<int64_t> g_game_thread{0};  // the one that submits
bool g_profiled = false;

bool test_on() {
    static const bool on = std::getenv("NX_PERF_TEST") && std::getenv("NX_PERF_TEST")[0] == '1';
    return on;
}

bool counted() { return g_step_frames > kSettle && !g_profile_until; }

void report() {
    log("perf test: after %llu rounds, busy frames only (%llu draws or more):",
        (unsigned long long)(g_step / (2 * kCount)), (unsigned long long)kBusyDraws);
    for (int k = 0; k < kCount; k++) {
        const Sums& s = g_sums[k];
        if (!s.frames) continue;
        const double n = double(s.frames), ms = double(s.period_ns) / 1e6 / n;
        log("perf test:   %s: %llu frames, %.2f ms per frame (%.1f fps), %.0f%% over 33.4 ms, replay %.2f ms, GPU %.2f "
            "ms, %.0f draws", kVariants[k].name, (unsigned long long)s.frames, ms, 1000.0 / ms,
            100.0 * double(s.slow) / n, double(s.replay_ns) / 1e6 / n,
            s.gpu_frames ? double(s.gpu_ns) / 1e6 / double(s.gpu_frames) : 0.0, double(s.draws) / n);
    }
    gpu_trail_log_times();
}

// NX_REPLAY_THREAD=2, or the variant: with the replay beside the game, the scheduler left the longer of the two on the
// middle cores for three quarters of the time in the Thor's log (the fastest one went to the game), and the replay took
// 10-15% longer than without the thread. Again now and then: Android moves threads between cpusets.
void place_threads() {
    static const bool set = std::getenv("NX_REPLAY_THREAD") && std::getenv("NX_REPLAY_THREAD")[0] == '2';
    static bool now = false;
    static uint64_t submits = 0;
    if (!worker_on()) return;
    const bool want = test_on() ? kVariants[g_variant].prime : set;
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
    return test_on() ? kVariants[g_variant].trail_split : set;
}

int perf_early_parts() {
    static const int set = std::getenv("NX_EARLY_SUBMIT") ? std::clamp(std::atoi(std::getenv("NX_EARLY_SUBMIT")), 0, 3) : 0;
    return test_on() ? kVariants[g_variant].early : set;
}

int perf_shadows() {
    static const int set = [] {
        const char* e = std::getenv("NX_SHADOWS");
        return e && (e[0] == '0' || e[0] == '2') ? e[0] - '0' : 1;
    }();
    const int v = test_on() ? kVariants[g_variant].shadows : -1;
    return v < 0 ? set : v;
}

bool perf_test_on() { return test_on(); }
bool perf_time_passes() { return test_on() && g_variant == 1 && counted(); }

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
    if (now - g_step_from >= kStepNs) {
        g_step++, g_step_from = now, g_step_frames = 0, g_last_begin = 0;
        const int at = int(g_step % (2 * kCount));
        g_variant = at < kCount ? at : 2 * kCount - 1 - at;
        if (at == 0) {
            report();
            // The profile waits until some of it was busy.
            if (!g_profiled && g_step >= 2 * kCount && g_sums[2].frames >= 120) {
                g_profiled = true, g_variant = 2, g_profile_until = now + 12'000'000'000ull;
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
    if (!counted() || draws < kBusyDraws || !period || period > 250'000'000) return;  // a load is not a frame
    Sums& s = g_sums[g_variant];
    s.frames++, s.period_ns += period, s.replay_ns += replay_ns, s.draws += draws, s.slow += period > 33'400'000;
}

void perf_gpu_time(uint64_t ns) {
    if (!test_on() || !counted()) return;
    Sums& s = g_sums[g_variant];
    s.gpu_ns += ns, s.gpu_frames++;
}

}  // namespace nx::nvn
