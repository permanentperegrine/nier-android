// The hooks on NieR's indirect light. Every part of the level is, in each update, either not due (its changes are added up)
// or due (searched for changes and solved where they are enough): still_light.h does either without the search where the
// outcome is certain, else the game's own function runs. NX_STILL_LIGHT=0 (at once): always the game's own.
#include "lighting.h"

#include <atomic>

#include <nx/runtime.h>

#include "platform.h"
#include "still_light.h"

namespace nx::nvn {
bool perf_still_light();  // nvn_perf_test.cpp
}

namespace nier::light {

namespace {

using namespace nx;

uint64_t g_add_up = 0, g_solve = 0, g_check = 0;  // the game's own
uint64_t g_name = 0;                              // what g_add_up calls itself in the check's complaints
Still g_still;

struct Counts {
    std::atomic<uint64_t> calls{0}, spared{0}, spent_ns{0};
};
Counts g_added, g_solved;
std::atomic<uint64_t> g_still_changes{0}, g_nothing{0}, g_unknown{0}, g_logged{0};

void log_counts() {
    constexpr uint64_t kEvery = 30'000'000'000ull;
    const uint64_t now = plat::monotonic_ns();
    uint64_t last = g_logged.load(std::memory_order_relaxed);
    if (now - last < kEvery || !g_logged.compare_exchange_strong(last, now) || !last) return;
    auto take = [](std::atomic<uint64_t>& v) { return v.exchange(0, std::memory_order_relaxed); };
    const double s = double(now - last) / 1e9;
    const uint64_t added = take(g_added.calls), added_spared = take(g_added.spared), solved = take(g_solved.calls), solved_spared = take(g_solved.spared);
    log("light: parts of the level a second: %.0f due, %.0f left alone, %.0f searched and nothing solved, %.0f of a form not known; %.0f not due, "
        "%.0f changed by nothing, %.0f added up here; %.2f + %.2f ms of processor time a second", double(solved) / s, double(solved_spared) / s,
        double(take(g_nothing)) / s, double(take(g_unknown)) / s, double(added) / s, double(take(g_still_changes)) / s, double(added_spared) / s,
        double(take(g_solved.spent_ns)) / 1e6 / s, double(take(g_added.spent_ns)) / 1e6 / s);
}

struct Timed {
    Counts& counts;
    const uint64_t from = plat::monotonic_ns();
    ~Timed() {
        counts.calls.fetch_add(1, std::memory_order_relaxed);
        counts.spent_ns.fetch_add(plat::monotonic_ns() - from, std::memory_order_relaxed);
    }
};

const uint64_t* guest_list(uint64_t p) { return reinterpret_cast<const uint64_t*>(p); }

// (task, list, uint32_t* microseconds, uint32_t* solved): 1, or 0 for a task the solver rejects. `list` is scratch memory:
// the solver's check of the task fills it with the part's inputs, out of the task's own list, before anything reads it.
void add_up(CPU& c) {
    log_counts();
    const Timed timed{g_added};
    if (!nvn::perf_still_light()) return call(c, g_add_up);
    const uint64_t task = c.x[0], list = c.x[1], spent = c.x[2], solved = c.x[3];
    st<uint32_t>(solved, 0);
    st<uint32_t>(spent, 0);
    c.x[2] = g_name;
    call(c, g_check);
    if (!(c.x[0] & 1)) {
        c.x[0] = 0;
        return;
    }
    const uint64_t part = at<uint64_t>(at<uint64_t>(task) + 0x30), noted = at<uint64_t>(task + 0x60);
    const int blocks = at<int32_t>(part + 8), count = at<int32_t>(part + 12);
    constexpr int kMost = 1024;
    float v[kMost];
    if (blocks <= 0 || count <= 0 || count > kMost || !changes(guest_list(list), count, v)) {
        c.x[0] = task, c.x[1] = list, c.x[2] = spent, c.x[3] = solved;
        return call(c, g_add_up);
    }
    if (all_zero(v, count)) g_still_changes.fetch_add(1, std::memory_order_relaxed);
    else add_changes(part, blocks, v, count, reinterpret_cast<float*>(noted));
    g_added.spared.fetch_add(1, std::memory_order_relaxed);
    c.x[0] = 1;
}

// (task, part, list, scratch memory, uint32_t* solved): 1. The list is filled: its caller made the check.
void solve(CPU& c) {
    const Timed timed{g_solved};
    if (!nvn::perf_still_light()) return call(c, g_solve);
    const uint64_t task = c.x[0], part = c.x[1], inputs = c.x[2], solved = c.x[4];
    const uint64_t before = g_still.ask(part) ? decided_by(task, part, guest_list(inputs)) : 0;
    if (before && g_still.same(part, before)) {
        g_solved.spared.fetch_add(1, std::memory_order_relaxed);
        st<uint32_t>(solved, 0);
        c.x[0] = 1;
        return;
    }
    call(c, g_solve);
    const bool nothing = (c.x[0] & 1) && ld<uint32_t>(solved) == 0;
    if (nothing) g_nothing.fetch_add(1, std::memory_order_relaxed);
    if (before) g_still.solved(part, before, nothing ? decided_by(task, part, guest_list(inputs)) : 0, nothing);
    else if (!at<uint64_t>(task + 0x60)) g_unknown.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace

void install(uint64_t add_up_at, uint64_t solve_at, uint64_t check_at, uint64_t name_at) {
#if NX_NCE  // the solver is only called directly, which recompiled code does without the function table
    g_check = check_at, g_name = name_at;
    if (add_up_at && solve_at && check_at) g_add_up = hook_function(add_up_at, add_up), g_solve = hook_function(solve_at, solve);
    if (!g_add_up || !g_solve) log("nier: indirect light not known (%llx %llx): left as it is", (unsigned long long)add_up_at, (unsigned long long)solve_at);
#else
    (void)add_up_at, (void)solve_at, (void)check_at, (void)name_at;
#endif
}

}  // namespace nier::light
