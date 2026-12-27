// The replay reads the indices of every mesh once a submit, for the vertices its draws fetch (fetched_range,
// nvn_written.cpp). In NieR that is megabytes of cold memory a frame: 5% of the replay thread on the Thor, the largest
// single cost in its profile. The lists of a submit are complete when its replay begins, so another core walks them ahead
// of it and leaves the ranges in a table. What it has not reached yet the replay works out itself, as before: it never
// waits for this thread, except at the end of the submit for the buffer being read.
//
// The answers are those the replay would find: nothing but the replay itself may write a submit's guest memory while it
// is replayed, and the pages it writes (index_ahead_wrote) are not answered for.
//
// With NX_KEEP_UPLOADS=2, which trusts geometry that has not changed for long, a range found the same kTrusted submits in a row
// is worked out in one submit of four from then on (up to three submits late when it changes, as the copies). In every submit
// again for a while after one of those did change.
//
// NX_INDEX_AHEAD=0: off, 1: on. Default: on on Android devices with at least 6 cores, else off.
#include "nvn_index_ahead.h"

#include <algorithm>
#include <atomic>
#include <bitset>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>

#include "nvn_index_range.h"
#include "platform.h"

namespace nx::nvn {

namespace {

constexpr uint32_t kSlots = 8192;  // at most half are used: NieR's busy scenes draw ~500 different index buffers
// Filled by the thread and then stamped with the submit's number; never changed again while that submit lasts.
struct Slot {
    std::atomic<uint64_t> submit{0};
    const uint8_t* p = nullptr;
    uint32_t count = 0, index_bytes = 0;
    uint32_t same = 0;  // submits in a row, each right after the other, with this range
    IndexAhead range;
};
Slot g_slots[kSlots];
constexpr uint32_t kTrusted = 60;
constexpr uint64_t kWary = 120;  // submits
uint32_t g_used = 0;             // the thread's, and the next one
uint64_t g_wary_until = 0;

// Never destroyed: the thread may be asleep on them when the process ends.
std::mutex& g_lock = *new std::mutex;
std::condition_variable& g_cv = *new std::condition_variable;
bool g_work = false;                    // under g_lock
std::atomic<bool> g_busy{false};        // from begin until the thread is through with the submit
std::atomic<bool> g_stop{false};        // end: leave the rest
std::vector<std::shared_ptr<CmdList>> g_lists;  // the thread's while g_busy
uint64_t g_submit = 1;                  // these two are written while the thread is not busy
bool g_trust = false;

// The replay's own.
bool g_open = false;
constexpr uint32_t kPageBits = 12, kPages = 4096;
std::bitset<kPages> g_written;  // by a hash of the page: a page counted as written by mistake costs a scan
// Larger writes, exactly: NieR's light lists alone are 1,300 pages, a third of the set, and half of all ranges met one by mistake.
constexpr uint64_t kLargePages = 16;
std::vector<std::pair<uint64_t, uint64_t>> g_large;  // first and last page
uint64_t g_found = 0, g_missed = 0, g_end_ns = 0;
std::atomic<uint64_t> g_scanned{0}, g_scan_bytes{0}, g_scan_ns{0}, g_trusted{0};

uint32_t page_slot(uint64_t page) { return uint32_t(page * 0x9E3779B97F4A7C15ull >> 52); }
uint32_t slot_of(const uint8_t* p, uint32_t count) {
    return uint32_t((uint64_t(uintptr_t(p)) ^ uint64_t(count) << 40) * 0x9E3779B97F4A7C15ull >> 32);
}

void scan(const uint8_t* p, uint32_t count, uint32_t bytes) {
    for (uint32_t k = slot_of(p, count);; k++) {
        Slot& s = g_slots[k & (kSlots - 1)];
        if (s.submit.load(std::memory_order_relaxed) == g_submit) {
            if (s.p == p && s.count == count && s.index_bytes == bytes) return;  // another pass's draw of the mesh
            continue;
        }
        const bool known = s.submit.load(std::memory_order_relaxed) + 1 == g_submit && s.p == p && s.count == count && s.index_bytes == bytes;
        if (!known) s.same = 0;
        if (g_trust && s.same >= kTrusted && g_submit >= g_wary_until && (g_submit + slot_of(p, count)) % 4) {
            s.submit.store(g_submit, std::memory_order_release);
            g_used++;
            g_trusted.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        const IndexAhead before = s.range;
        s.p = p, s.count = count, s.index_bytes = bytes;
        s.range = {};
        s.range.any = index_range(p, count, bytes, s.range.lo, s.range.hi);
        const bool same = known && s.range.any == before.any && s.range.lo == before.lo && s.range.hi == before.hi;
        if (known && !same && s.same >= kTrusted) g_wary_until = g_submit + kWary;
        s.same = same ? s.same + 1 : 0;
        s.submit.store(g_submit, std::memory_order_release);
        g_used++;
        g_scanned.fetch_add(1, std::memory_order_relaxed);
        g_scan_bytes.fetch_add(uint64_t(count) * bytes, std::memory_order_relaxed);
        return;
    }
}

bool walk(const CmdList& list, int depth) {  // false: stop
    for (const Cmd& c : list.cmds) {
        if (c.op == Cmd::DrawElements) {
            if (g_stop.load(std::memory_order_relaxed) || g_used >= kSlots / 2) return false;
            // Within its pool: the replay may skip this draw (a condition, no program), and then its indices need not be
            // there at all.
            const uint64_t count = uint32_t(c.i[0]), bytes = index_size(c.mask);
            uint64_t at = 0;
            const MemoryPool* pool = count ? pool_at_gpu(c.a[0], &at) : nullptr;
            if (pool && pool->memory && at + count * bytes <= pool->size)
                scan(reinterpret_cast<const uint8_t*>(pool->memory + at), uint32_t(count), uint32_t(bytes));
        } else if (c.op == Cmd::CallList && depth < 8) {
            if (auto l = command_list(c.a[0]); l && !walk(*l, depth + 1)) return false;
        }
    }
    return true;
}

void thread_main() {
    plat::set_thread_name("nvn ahead");
    for (uint64_t n = 0;; n++) {
        if (n % 256 == 0) plat::place_middle_cores();  // the replay keeps the fastest one
        {
            std::unique_lock lk(g_lock);
            g_cv.wait(lk, [] { return g_work; });
            g_work = false;
        }
        const uint64_t t0 = plat::monotonic_ns();
        g_used = 0;
        for (const auto& l : g_lists)
            if (!walk(*l, 0)) break;
        g_scan_ns.fetch_add(plat::monotonic_ns() - t0, std::memory_order_relaxed);
        g_busy.store(false, std::memory_order_release);
    }
}

bool ahead_on() {
    static const bool on = [] {
        const uint32_t cores = std::thread::hardware_concurrency();
        const char* e = std::getenv("NX_INDEX_AHEAD");
#if defined(__ANDROID__)
        const bool want = e && (e[0] == '0' || e[0] == '1') ? e[0] == '1' : cores >= 6;
#else
        const bool want = e && e[0] == '1';
#endif
        if (want) std::thread(thread_main).detach();
        log("nvn: index ranges %s (%u cores, NX_INDEX_AHEAD)", want ? "worked out ahead on a thread" : "by the replay", cores);
        return want;
    }();
    return on;
}

}  // namespace

void index_ahead_begin(const std::vector<std::shared_ptr<CmdList>>& lists, bool trust) {
    if (!ahead_on()) return;
    index_ahead_end();
    g_submit++, g_trust = trust, g_written.reset(), g_large.clear();
    g_lists = lists;
    g_stop.store(false, std::memory_order_relaxed);
    g_busy.store(true, std::memory_order_relaxed);
    {
        std::lock_guard lk(g_lock);
        g_work = true;
    }
    g_cv.notify_one();
    g_open = true;
}

void index_ahead_end() {
    if (!g_open) return;
    g_open = false;
    const uint64_t t0 = plat::monotonic_ns();
    g_stop.store(true, std::memory_order_relaxed);
    while (g_busy.load(std::memory_order_acquire)) plat::yield();
    g_lists.clear();
    g_end_ns += plat::monotonic_ns() - t0;
}

bool index_ahead_find(const uint8_t* p, uint32_t count, uint32_t index_bytes, IndexAhead& out) {
    if (!g_open) return false;
    for (uint32_t k = slot_of(p, count);; k++) {
        Slot& s = g_slots[k & (kSlots - 1)];
        if (s.submit.load(std::memory_order_acquire) != g_submit) break;
        if (s.p != p || s.count != count || s.index_bytes != index_bytes) continue;
        const uint64_t last = (uint64_t(uintptr_t(p)) + uint64_t(count) * index_bytes - 1) >> kPageBits;
        const uint64_t first = uint64_t(uintptr_t(p)) >> kPageBits;
        for (const auto& [from, to] : g_large)
            if (first <= to && last >= from) return s.same = 0, g_missed++, false;
        if (g_written.any())
            for (uint64_t page = first; page <= last; page++)
                if (g_written[page_slot(page)]) return s.same = 0, g_missed++, false;  // the thread reads `same` in the next submit
        out = s.range;
        g_found++;
        return true;
    }
    g_missed++;
    return false;
}

void index_ahead_wrote(const uint8_t* p, uint64_t size) {
    if (!g_open || !size) return;
    const uint64_t first = uint64_t(uintptr_t(p)) >> kPageBits, last = (uint64_t(uintptr_t(p)) + size - 1) >> kPageBits;
    if (last - first >= kLargePages && g_large.size() < 32) return void(g_large.push_back({first, last}));
    if (last - first >= kPages) return void(g_written.set());
    for (uint64_t page = first; page <= last; page++) g_written.set(page_slot(page));
}

void index_ahead_log(uint64_t frames) {
    const uint64_t n = g_scanned.exchange(0), bytes = g_scan_bytes.exchange(0), ns = g_scan_ns.exchange(0), trusted = g_trusted.exchange(0);
    if ((n || trusted) && frames) {
        const double f = double(frames);
        log("nvn: index ranges per frame: %.0f read ahead (%.2f MB in %.2f ms of that thread's time), %.0f known from before, %.0f used, "
            "%.0f read by the replay itself, %.3f ms waited at the end", double(n) / f, double(bytes) / 1e6 / f,
            double(ns) / 1e6 / f, double(trusted) / f, double(g_found) / f, double(g_missed) / f, double(g_end_ns) / 1e6 / f);
    }
    g_found = g_missed = g_end_ns = 0;
}

}  // namespace nx::nvn
