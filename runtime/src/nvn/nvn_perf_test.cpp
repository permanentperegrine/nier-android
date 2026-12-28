// The switches of the replay that can change while the game runs, and NX_PERF_TEST=1 (the launcher's "Performance
// test"), which compares them on a player's device in one run: every 8 s another variant, there and back again
// (0 1 2 2 1 0), so that a scene which gets heavier or a device which gets warmer weighs on all of them alike.
// The log gets each variant's averages over the busy frames after every round, with what each render pass costs the GPU
// (variants 0 and 1, nvn_gpu_trail.cpp), and after the first round a profile
// of the replay thread (10 s, variant 1 throughout). Everything here runs on the thread that replays, under the GPU
// lock. NX_PERF_TEST=2 (its "Power test") changes single parts of a frame instead, for the battery's power (power_log.cpp),
// and after its first round logs a profile of all threads;
// 3, its "Flicker test", is nvn_flicker_test.cpp; 4, "General", only lets the player mark moments and changes
// nothing. The test and the player's own settings can change during play (nvn_live_settings.h): perf_begin_submit takes them.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <utility>

#include "nvn.h"
#include "nvn_copy_threads.h"
#include "nvn_far_detail.h"
#include "nvn_flicker_test.h"
#include "nvn_frame_rows.h"
#include "nvn_live_settings.h"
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
// NX_PERF_TEST=2 ("Power test"): what the parts of a frame cost in watts, each against 0, on battery and standing still. The
// battery's current follows a change slowly, so each runs longer and its first seconds do not count. All else stays the player's:
// only the fields named here count (power()).
struct PowerStep {
    const char* name;
    int scale = 0;         // the 3D resolution held there, in ten thousandths (NX_NIER_MIN_SCALE)
    int shadows = -1;      // NX_SHADOWS
    int map_rate = 0;      // NX_MAP_RATE
    bool check_all = false;  // kept geometry compared in every frame (NX_KEEP_UPLOADS=1): what comparing costs
    bool trail_off = false;  // no hang diagnosis at all
    int cap = 0;
    int lookups = -1;  // NX_DIRECT_LOOKUPS
    int lean = -1;     // NX_LEAN_RESULTS
    int recording = -1;  // NX_LEAN_RECORDING
    int calls = -1;    // NX_LEAN_CALLS
    int light = -1;    // NX_STILL_LIGHT
    int wake = -1;     // NX_QUICK_WAKE
    int clears = -1;   // NX_CLEARS_V2
    int far = -1;      // NX_FAR_DETAIL
    int split = -1;    // as NX_HANG_DIAGNOSIS=2
    bool top_clock = false;  // the GPU at its highest clock, as with NX_GPU_TURBO=1
};
// What the parts of a frame cost was measured with builds 80 and 86 (THOR-2612.md), what was made cheaper with later ones. Now: where
// the GPU's time goes that neither pixels nor triangles nor shadows account for. At its top clock against its own choice tells whether it has more to
// give, and whether a lower clock hides what is saved; whole passes what the ~50 cuts for the hang diagnosis cost. The passes are timed for each
// step. The 3D resolution stays at its floor throughout, or the dynamic resolution would use up what is saved.
constexpr PowerStep kPower[] = {
    {.name = "0: as set, passes cut for the hang diagnosis", .split = 1},
    {.name = "1: 3D resolution at 50%", .scale = 5000, .split = 1},
    {.name = "2: GPU at its top clock", .split = 1, .top_clock = true},
    {.name = "3: GPU at its top clock, 3D resolution at 50%", .scale = 5000, .split = 1, .top_clock = true},
    {.name = "4: passes whole (NX_HANG_DIAGNOSIS=1)", .split = 0},
};
constexpr int kMost = int(std::max(std::size(kVariants), std::size(kPower)));
bool power_test() {
    return live(Live::Test) == 2;
}
// Within the lists: another thread may ask just as the test changes.
const Variant& variant(int k) { return kVariants[std::min(k, int(std::size(kVariants)) - 1)]; }
const char* step_name(int k) { return power_test() ? kPower[std::min(k, int(std::size(kPower)) - 1)].name : variant(k).name; }
int variants() { return power_test() ? int(std::size(kPower)) : int(std::size(kVariants)); }
uint64_t step_ns() { return power_test() ? 12'000'000'000ull : 8'000'000'000ull; }
uint64_t watts_after_ns() { return power_test() ? 4'000'000'000ull : 3'000'000'000ull; }
constexpr const char* kTests[] = {"no", "speed", "power", "flicker", "general"};  // by NX_PERF_TEST
constexpr uint64_t kSettle = 45;     // frames left out after a change (submits in flight, the dynamic resolution)
constexpr uint64_t kBusyDraws = 600;  // lighter frames run at the frame limit whatever the variant
constexpr uint64_t kPlayDraws = 200;  // the power test wants play, not busy places
uint64_t least_draws() { return power_test() ? kPlayDraws : kBusyDraws; }

struct Sums {
    uint64_t frames = 0, period_ns = 0, replay_ns = 0, gpu_ns = 0, gpu_frames = 0, draws = 0, slow = 0, watts_n = 0;
    Triangles triangles;
    uint64_t chosen[FarDetail::kLevels] = {};  // FarDetail::chosen
    double watts = 0, clocks[3] = {}, gpu_clock = 0;  // clocks: MHz, summed over the samples of watts
};
Sums g_sums[kMost];
std::atomic<int> g_variant{0};  // written by the replay, read by the game's thread too
SettingHistory& g_history = *new SettingHistory;  // of g_variant
uint64_t g_watts_seen = 0;
bool g_busy = false;  // the last submit had least_draws() or more, with those left out
uint64_t g_step = 0, g_step_from = 0, g_step_frames = 0, g_last_begin = 0;
uint64_t g_profile_until = 0;
bool g_profiled = false;

bool test_on() {
    const int test = live(Live::Test);
    return test == 1 || test == 2;
}

// The step of the power test, if it is on.
const PowerStep* power() {
    return power_test() ? &kPower[std::min(int(g_variant), int(std::size(kPower)) - 1)] : nullptr;
}
bool speed_test() { return live(Live::Test) == 1; }

Triangles g_triangles_seen;
uint32_t g_chosen_seen[FarDetail::kLevels] = {};

bool counted() { return g_step_frames > kSettle && !g_profile_until; }

void report() {
    log("perf test: after %llu rounds, frames with work only (%llu draws or more):",
        (unsigned long long)(g_step / uint64_t(2 * variants())), (unsigned long long)least_draws());
    for (int k = 0; k < variants(); k++) {
        const Sums& s = g_sums[k];
        if (!s.frames) continue;
        const double n = double(s.frames), ms = double(s.period_ns) / 1e6 / n;
        char watts[128] = "";
        if (const double w = double(s.watts_n); w > 0)
            std::snprintf(watts, sizeof watts, ", %.2f W, CPU at %.0f/%.0f/%.0f MHz, GPU at %.0f", s.watts / w, s.clocks[0] / w, s.clocks[1] / w, s.clocks[2] / w, s.gpu_clock / w);
        const Sums& first = g_sums[0];
        if (k && power_test() && s.watts_n && first.watts_n)
            std::snprintf(watts + std::strlen(watts), sizeof watts - std::strlen(watts), ", %+.2f W against 0",
                          s.watts / double(s.watts_n) - first.watts / double(first.watts_n));
        log("perf test:   %s: %llu frames, %.2f ms per frame (%.1f fps), %.0f%% over 33.4 ms, replay %.2f ms, GPU %.2f "
            "ms, %.0f draws%s", step_name(k), (unsigned long long)s.frames, ms, 1000.0 / ms,
            100.0 * double(s.slow) / n, double(s.replay_ns) / 1e6 / n,
            s.gpu_frames ? double(s.gpu_ns) / 1e6 / double(s.gpu_frames) : 0.0, double(s.draws) / n, watts);
        const auto thousands = [&](uint64_t v) { return double(v) / 1000 / n; };
        const auto each = [&](int level) { return double(s.chosen[level]) / n; };
        log("perf test:      thousand triangles a frame: %.0f in shadow maps, %.0f in the depth pass, %.0f in the others; meshes by "
            "detail level: %.0f / %.0f / %.0f / %.0f / %.0f, not drawn for their size %.0f", thousands(s.triangles.shadow), thousands(s.triangles.depth),
            thousands(s.triangles.colour), each(1), each(2), each(3), each(4), each(5), each(0));
    }
    for (int k = 0; k < variants(); k++) gpu_trail_log_times(k, power_test() ? step_name(k) : nullptr);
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
    if (speed_test() && variant(g_variant).first != first) first = !first, plat::put_thread_first(first ? plat::kReplayNice : 0);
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
    if (const PowerStep* p = power(); p && p->split >= 0) return p->split != 0;
    return speed_test() ? variant(g_variant).trail_split : live(Live::HangDiagnosis) == 2;
}

int perf_early_parts() {
    return speed_test() ? variant(g_variant).early : live(Live::EarlyParts);
}

bool perf_late_results() {
    return test_on() && !power_test() ? variant(g_variant).late : live(Live::LateResults) != 0;
}

// The games' dynamic resolution is made to hold the frame rate (nvn_gpu_busy.cpp). 0: off. How far
// down it may go is the game's own setting (NieR: NX_NIER_MIN_SCALE).
bool perf_hold_fps() {
    return test_on() && !power_test() ? variant(g_variant).hold : live(Live::HoldFps) != 0;
}

// How far down the 3D resolution may go, in ten thousandths. The speed test compares NX_HOLD_FPS down to 75%.
int perf_min_scale() {
    const int set = live(Live::MinScale);
    if (const PowerStep* p = power(); p && p->scale) return p->scale;
    return speed_test() ? std::max(set, 7500) : set;
}

// The flicker test compares frames pixel by pixel, so it wants one size too.
bool perf_hold_floor() {
    if (power()) return true;
    if (test_on() && !power_test()) return false;
    const int hold = live(Live::HoldFps);
    return hold == 2 || (hold && live(Live::Test) == 3);
}

bool perf_keep_uploads() {
    return test_on() && !power_test() ? variant(g_variant).keep : live(Live::KeepUploads) != 0;
}

bool perf_keep_trusted() {
    if (const PowerStep* p = power(); p && p->check_all) return false;
    return test_on() && !power_test() ? variant(g_variant).trusted : live(Live::KeepUploads) == 2;
}

int perf_lookups() {
    const PowerStep* p = power();
    return p && p->lookups >= 0 ? p->lookups : live(Live::Lookups);
}

bool perf_compares_lookups() { return power_test(); }

bool perf_lean_recording() {
    const PowerStep* p = power();
    return p && p->recording >= 0 ? p->recording != 0 : live(Live::LeanRecording) != 0;
}

bool perf_lean_calls() {
    const PowerStep* p = power();
    return p && p->calls >= 0 ? p->calls != 0 : live(Live::LeanCalls) != 0;
}

bool perf_still_light() {
    const PowerStep* p = power();
    return p && p->light >= 0 ? p->light != 0 : live(Live::StillLight) != 0;
}

bool perf_quick_wake() {
    const PowerStep* p = power();
    return p && p->wake >= 0 ? p->wake != 0 : live(Live::QuickWake) != 0;
}

int perf_far_detail() {
    const PowerStep* p = power();
    return p && p->far >= 0 ? p->far : live(Live::FarDetail);
}

FarDetail& far_detail() {
    static FarDetail& f = *new FarDetail;
    return f;
}

// The game's threads read them at any moment: a frame may have some of either.
static void set_far_detail() {
    FarDetail& f = far_detail();
    __atomic_store_n(&f.counting, uint32_t(test_on()), __ATOMIC_RELAXED);
    float size = perf_far_detail() ? 0.6f : 1.0f, from = 25.0f;
    __atomic_store(&f.from, &from, __ATOMIC_RELAXED);
    __atomic_store(&f.size, &size, __ATOMIC_RELAXED);
}

int perf_lean_results() {
    const PowerStep* p = power();
    return p && p->lean >= 0 ? p->lean : live(Live::LeanResults);
}

bool perf_show_less() { return live(Live::ShowLess) != 0; }

int perf_skip_hidden() {
    // NX_PERF_TEST=3 compares whole frames, and NX_ZERO_DRAWS puts its own queries around the same draws.
    static const bool own_queries = std::getenv("NX_ZERO_DRAWS") != nullptr;
    const int test = live(Live::Test);
    if (own_queries || test == 3 || !skip_hidden_possible()) return 0;
    return test == 1 ? variant(g_variant).skip : live(Live::SkipHidden);
}

bool perf_clears_v2() {
    if (const PowerStep* p = power(); p && p->clears >= 0) return p->clears;
    return test_on() && !power_test() ? variant(g_variant).clears : live(Live::Clears) != 0;
}

bool perf_trail_off() {
    if (const PowerStep* p = power()) return p->trail_off;
    return speed_test() && variant(g_variant).trail_off;
}

int perf_map_rate() {
    const PowerStep* p = power();
    const int v = p ? p->map_rate : speed_test() ? variant(g_variant).map_rate : 0;
    return v ? v : live(Live::MapRate);
}

bool perf_pass_trim() {
    return speed_test() ? variant(g_variant).trim : live(Live::PassTrim) != 0;
}

int perf_frame_cap() {
    const PowerStep* p = power();
    if (const int cap = p ? p->cap : speed_test() ? variant(g_variant).cap : 0) return cap;
    const int v = live(Live::FpsCap);  // 30 and 60: the present interval (nvn_queue.cpp, the games' hooks)
    return v > 30 && v < 60 ? v : 0;
}

int perf_shadows() {
    const PowerStep* p = power();
    const int v = p ? p->shadows : speed_test() ? variant(g_variant).shadows : -1;
    return v < 0 ? live(Live::Shadows) : v;
}

bool perf_test_on() { return test_on(); }

// NX_PERF_TEST, 0: none of the tests. From any thread.
int perf_test_mode() { return live(Live::Test); }

// For a mark of the player's (games/nier/live.cpp), from any thread: what was on before `at` and until now, a line each.
static void profile_threads(int seconds);
static std::atomic<bool> g_log_passes{false};  // the general test: the passes' times since the last mark, by the replay's thread
void perf_log_settings(const char* prefix, uint64_t at, uint64_t before_ns) {
    uint32_t w = 0, h = 0;
    gpu_busy_scene_size(w, h);
    log("%s: %s test; the 3D scene at %ux%u; the player's settings: %s", prefix, kTests[live(Live::Test)], w, h, live_text().c_str());
    if (live(Live::Test) == 4) g_log_passes = true, profile_threads(20);  // the general test: the player says when, such as in a fight
    if (!test_on()) return;
    const uint64_t now = plat::monotonic_ns();
    const auto seconds = [&](uint64_t t) { return (double(t) - double(at)) / 1e9; };
    for (const SettingHistory::Span& s : g_history.between(at > before_ns ? at - before_ns : 0, now))
        log("%s: %+.1f to %+.1f s: %s test, %s", prefix, seconds(s.from), seconds(s.to), power_test() ? "power" : "speed",
            step_name(s.setting));
}
bool perf_time_passes() { return live(Live::Test) == 4 || test_on() && (power_test() || g_variant == 2) && counted(); }
int perf_timed_step() { return power_test() ? int(g_variant) : 0; }

static void step();

// What every thread does, for so many seconds, into the log. One at a time.
static void profile_threads(int seconds) {
    static std::atomic<bool> busy{false};
    if (busy.exchange(true)) {
        log("thread profile: one is running already");
        return;
    }
    log("thread profile: from now on for %d s, frame %llu", seconds, (unsigned long long)g_frame.load());
    std::thread([=] {
        plat::profile_threads_log(seconds);
        busy = false;
    }).detach();
}

static void log_general_passes() {
    gpu_trail_log_times(0, "frames in time"), gpu_trail_log_times(1, "frames that the GPU needed over 15 ms for");
    gpu_trail_clear_times();
}

// What the player changed in the game's menu since the last submit. Each goes into the log, whose exported part starts with
// the marks and these (LogMarks.java). A test starts from nothing, and one that ends says what it has.
static void take_changes() {
    const int was = live(Live::Test), next = live_asked(Live::Test);
    if (was == 4 && next != 4) log_general_passes();
    if (was != next && (was == 1 || was == 2)) report();
    const std::vector<LiveChange> changes = live_take();
    for (const LiveChange& c : changes) {
        if (c.which == Live::Test) log("SETTING: %s test -> %s test, frame %llu", kTests[c.from], kTests[c.to], (unsigned long long)g_frame.load());
        else log("SETTING: %s %d -> %d, frame %llu", c.name, c.from, c.to, (unsigned long long)g_frame.load());
        if (c.which != Live::Test) continue;
        std::fill(std::begin(g_sums), std::end(g_sums), Sums{});
        g_variant = 0, g_step = g_step_from = g_step_frames = g_last_begin = g_profile_until = 0;
        g_busy = g_profiled = false;
        g_history.clear();
        gpu_trail_clear_times();
        plat::perf_hint_share(100);
        flicker_restart();
    }
}

void perf_begin_submit() {
    take_changes();
    if (g_log_passes.exchange(false) || rows_ended()) log_general_passes();
    if (test_on()) step(), g_history.note(g_variant, plat::monotonic_ns());
    const PowerStep* const p = power();
    plat::gpu_top_clock(p && p->top_clock);
    hle_short_calls(perf_lean_calls());
    kernel_quick_wake(perf_quick_wake());
    set_far_detail();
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
    const Triangles before = std::exchange(g_triangles_seen, triangles_done()), after = g_triangles_seen;
    uint32_t chosen[FarDetail::kLevels];
    for (int k = 0; k < FarDetail::kLevels; k++) {
        const uint32_t v = __atomic_load_n(&far_detail().chosen[k], __ATOMIC_RELAXED);
        chosen[k] = v - std::exchange(g_chosen_seen[k], v);
    }
    const uint64_t now = plat::monotonic_ns(), period = g_last_begin ? now - g_last_begin : 0;
    g_last_begin = now;
    g_busy = draws + skip_left_out() >= least_draws();
    if (!counted() || !g_busy || !period || period > 250'000'000) return;  // a load is not a frame
    Sums& s = g_sums[g_variant];
    s.frames++, s.period_ns += period, s.replay_ns += replay_ns, s.draws += draws, s.slow += period > 33'400'000;
    s.triangles.shadow += after.shadow - before.shadow, s.triangles.depth += after.depth - before.depth;
    s.triangles.colour += after.colour - before.colour;
    for (int k = 0; k < FarDetail::kLevels; k++) s.chosen[k] += chosen[k];
    uint64_t samples = 0;
    const double watts = plat::battery_watts(samples);
    if (samples == g_watts_seen) return;
    if (now - g_step_from > watts_after_ns()) {
        s.watts += watts, s.watts_n++;
        for (int k = 0; k < 3; k++) s.clocks[k] += plat::cpu_clock(k);
        s.gpu_clock += plat::gpu_clock();
    }
    g_watts_seen = samples;
}

void perf_gpu_time(uint64_t ns) {
    if (!test_on() || !counted() || !g_busy) return;
    Sums& s = g_sums[g_variant];
    s.gpu_ns += ns, s.gpu_frames++;
}

}  // namespace nx::nvn
