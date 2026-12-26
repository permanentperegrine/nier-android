// NX_PASS_TRIM=1 (the launcher's "Skip unused targets"): attachments a pass does not touch are neither loaded nor stored
// (docs/nvn/android-perf/PHASE3.md G3). A tile GPU copies every attachment into its tile memory and back out, whatever
// the draws do with it. NieR keeps the depth buffer bound in ~8 full-screen passes that only use its stencil or nothing
// of it, draws its scene with depth writes off (the depth pass filled it) and its depth and shadow passes with a colour
// target whose channels are all masked off.
//
// The operations are chosen when the pass begins, before its draws are known, so they are a guess: what the pass with
// the same images and first shader needed last time. The guess never decides what is drawn: a draw that needs more ends
// the pass (nothing of what was left out had been touched) and begins one with everything (draw(), nvn_draw.cpp).
#include "nvn_pass_trim.h"

#include <algorithm>
#include <unordered_map>
#include <utility>

namespace nx::nvn {

namespace {

struct Known {
    uint32_t needs = 0;
    uint32_t misses = 0;
};
constexpr uint32_t kMisses = 4;      // a pass whose needs grew this often is begun whole from then on
constexpr size_t kPasses = 4096;     // names change as the game makes and frees targets: started over when full
std::unordered_map<uint64_t, Known> g_known;
PassTrimStats g_stats;

Known& known(uint64_t key) {
    if (g_known.size() >= kPasses && !g_known.count(key)) g_known.clear();
    return g_known[key];
}

}  // namespace

uint32_t pass_needs_expected(uint64_t key) {
    g_stats.passes++;
    const auto it = g_known.find(key);
    if (it == g_known.end() || !it->second.needs) {
        g_stats.unknown++;
        return kPassAll;
    }
    return it->second.misses >= kMisses ? uint32_t(kPassAll) : it->second.needs;
}

void pass_needs_seen(uint64_t key, uint32_t needs) {
    Known& k = known(key);
    // After a miss the needs only grow: passes that take turns would miss every other time.
    k.needs = k.misses ? k.needs | needs : needs;
}

void pass_needs_missed(uint64_t key, uint32_t needs) {
    g_stats.missed++;
    Known& k = known(key);
    k.misses++, k.needs |= needs;
}

PassTrimStats pass_trim_take_stats() { return std::exchange(g_stats, {}); }

}  // namespace nx::nvn
