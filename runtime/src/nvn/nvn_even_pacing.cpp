#include "nvn_even_pacing.h"

#include <algorithm>
#include <atomic>

#include <nx/runtime.h>

namespace nx::nvn {

uint64_t ScreenSlots::next(uint64_t now, uint64_t period, uint64_t lead) {
    if (!refresh_ || !shown_ || !period) return 0;
    const uint64_t each = (period + refresh_ / 2) / refresh_ * refresh_;  // for a picture
    if (each < 2 * refresh_) return 0;
    const uint64_t ready = now + lead;
    const uint64_t first = ready <= shown_ ? shown_ : shown_ + (ready - shown_ + refresh_ - 1) / refresh_ * refresh_;
    uint64_t slot = first;
    if (last_ && last_ + each + refresh_ / 2 >= first && last_ + each <= first + 2 * each) {
        // After the one before it, on a refresh as they are known now.
        const uint64_t want = last_ + each;
        slot = want <= shown_ ? shown_ : shown_ + (want - shown_ + refresh_ / 2) / refresh_ * refresh_;
        slot = std::max(slot, first);
    }
    last_ = slot;
    return slot - refresh_ / 2;
}

namespace {
std::atomic<uint64_t> g_period{0}, g_blocked{0};
}

void even_pacing_period(uint64_t ns) { g_period.store(ns, std::memory_order_relaxed); }
uint64_t even_pacing_period() { return g_period.load(std::memory_order_relaxed); }
void even_pacing_blocked(uint64_t ns) { g_blocked.fetch_add(ns, std::memory_order_relaxed); }
uint64_t even_pacing_take_blocked() { return g_blocked.exchange(0, std::memory_order_relaxed); }

void screen_told(uint32_t id, uint64_t queued, uint64_t at, uint64_t refresh) {
    static uint32_t last = 0;
    static uint64_t last_at = 0, held[5] = {}, skipped = 0, wait = 0, n = 0;
    if (last_at && at > last_at && id > last && id - last < 60 && refresh) {
        held[std::min<uint64_t>((at - last_at + refresh / 2) / refresh, 4)]++;
        skipped += id - last - 1;
    }
    last = id, last_at = at;
    wait += at > queued ? at - queued : 0;
    if (++n < 600) return;
    log("screen: a refresh every %.2f ms; pictures on it for 1/2/3/4 or more refreshes: %llu/%llu/%llu/%llu; %llu never shown; "
        "%.1f ms from being queued to being shown", double(refresh) / 1e6, (unsigned long long)held[1], (unsigned long long)held[2],
        (unsigned long long)held[3], (unsigned long long)held[4], (unsigned long long)skipped, double(wait) / 1e6 / double(n));
    for (uint64_t& h : held) h = 0;
    skipped = wait = n = 0;
}

}  // namespace nx::nvn
