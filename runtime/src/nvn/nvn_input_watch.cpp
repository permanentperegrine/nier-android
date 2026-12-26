// NX_WATCH_LIST=<fs hash>:<slot>:<bytes>: follows one uniform buffer of a fragment shader, a list of 96-byte entries that is read when
// the submit is replayed. NieR's light volumes (games/nier/game.cpp): on the Thor the light they give under a tent was
// missing in single frames, every fourth or so. This tells who loses it:
// - "changed before it was read": the game wrote the list between its submit and the replay (which then runs beside the
//   game, NX_REPLAY_THREAD), so the frame was drawn with another frame's list or half of one;
// - "for one frame only": entries were different in a single frame and as before in the next, so the game gave it like that;
// - neither: the light is lost after the list was read.
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "nvn_draw_state.h"
#include "nvn_input_watch.h"

namespace nx::nvn {
uint64_t hash_memory(const uint8_t* p, uint64_t size);  // nvn_sampler.cpp

struct WatchedLists {
    std::array<std::pair<const uint8_t*, uint64_t>, 8> at{};  // address -> hash when the submit was made
};

namespace {

constexpr uint64_t kEntries = 128;

struct Wanted {
    std::string fs;
    int slot = 0;
    uint64_t bytes = 0;  // 0: nothing is followed
};
const Wanted& wanted() {
    static const Wanted w = [] {
        Wanted v;
        const char* e = std::getenv("NX_WATCH_LIST");
        const char* one = e ? std::strchr(e, ':') : nullptr;
        const char* two = one ? std::strchr(one + 1, ':') : nullptr;
        if (two) v = {std::string(e, one), std::atoi(one + 1), std::min<uint64_t>(std::strtoull(two + 1, nullptr, 10), kEntries * 96)};
        return v;
    }();
    return w;
}

std::array<std::atomic<const uint8_t*>, 8> g_known{};  // where the list was seen, by the replay
std::shared_ptr<const WatchedLists> g_made;            // the submit being replayed
struct {
    uint64_t draws = 0, changed = 0, unknown = 0, one_frame = 0, moved = 0, missing = 0;
    int least = 1 << 30, most = 0;
} g_sum;

}  // namespace

std::shared_ptr<const WatchedLists> watch_submit() {
    if (!wanted().bytes) return nullptr;
    auto made = std::make_shared<WatchedLists>();
    for (size_t k = 0; k < g_known.size(); k++)
        if (const uint8_t* p = g_known[k].load(std::memory_order_acquire)) made->at[k] = {p, hash_memory(p, wanted().bytes)};
    return made;
}

void watch_replay(std::shared_ptr<const WatchedLists> made) { g_made = std::move(made); }

void watch_draw(const std::string& fs, const replay::Range* uniforms, int count) {
    const Wanted& w = wanted();
    if (!w.bytes || fs != w.fs) return;
    const uint64_t bytes = w.bytes;
    const replay::Range r = w.slot >= 0 && w.slot < count ? uniforms[w.slot] : replay::Range{};
    const uint8_t* p = r.address && r.size >= bytes ? replay::guest_bytes(r.address) : nullptr;
    if (!p) {
        if (g_sum.missing++ == 0) log("nvn: light list: slot %d has %llu bytes, not %llu", w.slot, (unsigned long long)r.size, (unsigned long long)bytes);
        return;
    }
    const uint64_t now = hash_memory(p, bytes);
    bool known = false;
    for (size_t k = 0; k < g_known.size() && !known; k++) {
        const uint8_t* at = g_known[k].load(std::memory_order_relaxed);
        if (!at) g_known[k].store(p, std::memory_order_release);
        known = !at || at == p;
        if (at != p) continue;
        if (!g_made || g_made->at[k].first != p) g_sum.unknown++;
        else if (g_made->at[k].second != now) g_sum.changed++;
    }
    if (!known) g_sum.moved++;
    static std::array<uint64_t, kEntries> before{}, last{};
    std::array<uint64_t, kEntries> list{};
    int entries = 0, single = 0;
    for (uint64_t k = 0; k < bytes / 96; k++) {
        uint64_t v[12];
        std::memcpy(v, p + 96 * k, 96);
        entries += std::any_of(v, v + 12, [](uint64_t x) { return x != 0; });
        list[k] = hash_memory(p + 96 * k, 96);
        single += list[k] == before[k] && list[k] != last[k];
    }
    g_sum.one_frame += single > 0;
    before = last, last = list;
    g_sum.least = std::min(g_sum.least, entries), g_sum.most = std::max(g_sum.most, entries);
    if (++g_sum.draws < 600) return;
    log("nvn: light list over %llu frames: %llu changed before it was read (%llu not known), %d to %d entries, %llu times "
        "different for one frame only, %llu times at a place not followed", (unsigned long long)g_sum.draws,
        (unsigned long long)g_sum.changed, (unsigned long long)g_sum.unknown, g_sum.least, g_sum.most,
        (unsigned long long)g_sum.one_frame, (unsigned long long)g_sum.moved);
    g_sum = {};
}

}  // namespace nx::nvn
