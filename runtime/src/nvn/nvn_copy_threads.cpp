// Upload copies on helper threads. A replayed frame copies 55-90 MB of vertices, indices and constants from guest
// memory to the upload ring in NieR's busy scenes. The ring is uncached (write-combined) memory on Adreno, where one
// core writes a few GB/s, so on an AYN Thor (Snapdragon 8 Gen 2) the replay took ~0.24 ms per MB: most of the 17-25 ms
// that held those scenes at 26-34 fps, on one core, with four other big cores mostly idle. Nothing on the replay thread
// looks at the copied bytes, so the big copies go to a queue which helper threads empty while the replay goes on
// recording, and everything is joined before the GPU is given a command buffer that reads them.
//
// The queue has one producer (the replay, under the GPU lock) and several consumers. A slot is taken by advancing
// g_tail and is free again when its copy is done, so a slot in use always describes a copy that may still be running:
// that is what copy_before_write looks through. The producer never waits for a helper to wake up: when the queue is full
// it copies itself, and copy_join takes the copies that nobody started.
//
// NX_COPY_THREADS=<n>: helpers, 0-4 (0: off). Default ("auto"): 2 on Android devices with at least 6 cores, else 0.
#include "nvn_copy_threads.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

#include <nx/runtime.h>

#include "nvn_frame_rows.h"
#include "platform.h"

namespace nx::nvn {

namespace {

constexpr uint32_t kSlots = 1024;
constexpr uint64_t kSmall = 4096;        // up to this a copy costs about as much as queueing it
constexpr uint64_t kPiece = 128 * 1024;  // bigger copies are cut, so that several cores share them
// A sleeping helper is woken for this much, ~100 us of its work, not for every copy: a wake is a futex call on the
// replay thread, and with 64 KB there were 70-100 of them per frame. What is left at a join the replay takes itself.
// Lazy (copy_lazy): woken for more at once and asleep sooner. In play the helpers had 5-6 ms of copies per frame and were
// awake for ~10, looking for more. The replay does not wait for them (0.05 ms at the joins), so later costs nothing.
constexpr uint64_t kWakeBytes = 512 * 1024, kLazyWakeBytes = 1536 * 1024;
constexpr uint64_t kBacklog = 8;                // copies waiting before a second helper is woken beside the first
constexpr uint64_t kSpinNs = 100'000, kLazySpinNs = 10'000;  // how long an idle helper looks for work before it sleeps
std::atomic<bool> g_lazy{false};

struct Copy {
    std::atomic<bool> busy{false};  // queued or running
    uint8_t* dst = nullptr;
    const uint8_t* src = nullptr;
    uint64_t size = 0;
    uint8_t* mid = nullptr;      // copy_async_kept: src goes here first, dst and also (unless null) are made from it
    uint8_t* also = nullptr;
    const uint8_t* with = nullptr;  // copy_same: src is compared with this, nothing is copied
    PieceHash* piece = nullptr;     // hashed: copied to dst, or (null) only checked
};
std::atomic<bool> g_marked{false};  // copy_check: a piece differs
void (*g_repair)() = nullptr;
std::atomic<bool> g_differs{false};  // copy_same: a piece was not the same
Copy g_copies[kSlots];
alignas(64) std::atomic<uint64_t> g_head{0};     // next slot to fill
alignas(64) std::atomic<uint64_t> g_tail{0};     // next slot to take
alignas(64) std::atomic<uint64_t> g_pending{0};  // queued and not done
// Never destroyed: helpers may be asleep on them when the process ends.
std::mutex& g_lock = *new std::mutex;
std::condition_variable& g_cv = *new std::condition_variable;
std::atomic<uint32_t> g_asleep{0};

// The producer's own.
uint64_t g_oldest = 0;                  // every slot before this one is done
uint64_t g_unannounced = 0;             // bytes queued since a helper was last woken
const uint8_t* g_lo = nullptr;          // span of the sources queued since the last join
const uint8_t* g_hi = nullptr;
struct Stats {
    uint64_t wakes = 0, queued = 0, queued_bytes = 0, inline_bytes = 0, joins = 0, join_ns = 0, before_writes = 0;
} g_stats;
std::atomic<uint64_t> g_helped_bytes{0}, g_helper_ns{0};

void relax() {
#if defined(__aarch64__)
    __asm__ __volatile__("isb");  // ~20 cycles on Cortex-A7xx, where yield is a nop
#else
    std::this_thread::yield();
#endif
}

// Of the bytes at `src`, copied to `dst` on the way unless that is null: both see the same bytes. To notice changes, not
// against anybody who makes collisions. 64 bytes a step in eight lanes (clang made scalar code of the loop, so NEON does
// the same sums by hand): each lane takes the product of its keyed halves and its neighbour's bytes, and the keys move on with every step, so that
// the order counts.
uint64_t hash_through(uint8_t* dst, const uint8_t* src, uint64_t size) {
    constexpr uint64_t kStep = 0x9E3779B97F4A7C15ull;
    alignas(64) uint64_t sum[8] = {}, key[8] = {0xBE4BA423396CFEB8ull, 0x1CAD21F72C81017Cull, 0xDB979083E96DD4DEull,
                                                0x1F67B3B7A4A44072ull, 0x78E5C0CC4EE679CBull, 0x2172FFCC7DD05A82ull,
                                                0x8E2443F7744608B8ull, 0x4C263A81E69035E0ull};
    const auto step = [&](const uint64_t (&v)[8]) {
        for (int k = 0; k < 8; k++) {
            const uint64_t x = v[k] ^ key[k];
            sum[k] += (x & 0xFFFFFFFFu) * (x >> 32) + v[k ^ 1];
        }
        for (int k = 0; k < 8; k++) key[k] += kStep;
    };
    uint64_t at = 0;
#if defined(__aarch64__)
    uint64x2_t s[4], q[4];
    for (int k = 0; k < 4; k++) s[k] = vdupq_n_u64(0), q[k] = vld1q_u64(key + 2 * k);
    const uint64x2_t on = vdupq_n_u64(kStep);
    for (; at + 64 <= size; at += 64) {
        const uint8x16x4_t v = vld1q_u8_x4(src + at);
        if (dst) vst1q_u8_x4(dst + at, v);
        for (int k = 0; k < 4; k++) {
            const uint64x2_t d = vreinterpretq_u64_u8(v.val[k]), x = veorq_u64(d, q[k]);
            s[k] = vmlal_u32(vaddq_u64(s[k], vextq_u64(d, d, 1)), vmovn_u64(x), vshrn_n_u64(x, 32));
            q[k] = vaddq_u64(q[k], on);
        }
    }
    for (int k = 0; k < 4; k++) vst1q_u64(sum + 2 * k, s[k]), vst1q_u64(key + 2 * k, q[k]);
#endif
    for (; at + 64 <= size; at += 64) {
        uint64_t v[8];
        std::memcpy(v, src + at, 64);
        if (dst) std::memcpy(dst + at, v, 64);
        step(v);
    }
    if (at < size) {
        uint64_t v[8] = {};
        std::memcpy(v, src + at, size - at);
        if (dst) std::memcpy(dst + at, v, size - at);
        step(v);
    }
    uint64_t h = size * kStep;
    for (int k = 0; k < 8; k++) h = (h ^ sum[k] ^ sum[k] >> 29) * 0xBF58476D1CE4E5B9ull, h ^= h >> 32;
    return h;
}

void run(const Copy& c) {
    if (c.piece) {
        const uint64_t h = hash_through(c.dst, c.src, c.size);
        if (h == c.piece->hash) return;
        c.piece->differs = true;
        if (c.dst) c.piece->hash = h;
        else g_marked.store(true, std::memory_order_release);
        return;
    }
    if (c.with) {
        if (!g_differs.load(std::memory_order_relaxed) && std::memcmp(c.src, c.with, c.size) != 0)
            g_differs.store(true, std::memory_order_relaxed);
        return;
    }
    if (c.mid) std::memcpy(c.mid, c.src, c.size);
    std::memcpy(c.dst, c.mid ? c.mid : c.src, c.size);
    if (c.also) std::memcpy(c.also, c.mid, c.size);
}

// One queued copy, if there is one. Returns its size, 0 when the queue is empty.
uint64_t take_one() {
    uint64_t t = g_tail.load(std::memory_order_relaxed);
    do {
        if (t >= g_head.load(std::memory_order_acquire)) return 0;
    } while (!g_tail.compare_exchange_weak(t, t + 1, std::memory_order_acq_rel, std::memory_order_relaxed));
    Copy& c = g_copies[t % kSlots];
    const uint64_t size = c.size;
    run(c);
#if defined(__aarch64__)
    // The barrier the driver issues before it starts the GPU runs on the replay's core and does not drain this core's
    // write-combining buffer.
    __asm__ __volatile__("dsb st" ::: "memory");
#endif
    c.busy.store(false, std::memory_order_release);
    g_pending.fetch_sub(1, std::memory_order_release);
    return size;
}

bool work() { return g_tail.load(std::memory_order_seq_cst) < g_head.load(std::memory_order_seq_cst); }

void helper() {
    plat::set_thread_name("nvn copy");
    for (uint64_t naps = 0;; naps++) {
        if (naps % 256 == 0) plat::place_middle_cores();  // the replay keeps the fastest core; again now and then: Android moves threads between cpusets
        uint64_t idle_from = 0;
        for (;;) {
            const uint64_t t0 = plat::monotonic_ns();
            if (uint64_t n = take_one()) {
                g_helped_bytes.fetch_add(n, std::memory_order_relaxed);
                g_helper_ns.fetch_add(plat::monotonic_ns() - t0, std::memory_order_relaxed);
                idle_from = 0;
                continue;
            }
            if (!idle_from) idle_from = t0;
            if (t0 - idle_from > (g_lazy.load(std::memory_order_relaxed) ? kLazySpinNs : kSpinNs)) break;
            for (int k = 0; k < 16; k++) relax();
        }
        std::unique_lock lk(g_lock);
        g_asleep.fetch_add(1, std::memory_order_seq_cst);
        g_cv.wait(lk, work);
        g_asleep.fetch_sub(1, std::memory_order_seq_cst);
    }
}

void queue(uint8_t* dst, const uint8_t* src, uint64_t size, uint8_t* mid = nullptr, uint8_t* also = nullptr,
           const uint8_t* with = nullptr, PieceHash* piece = nullptr) {
    const uint64_t h = g_head.load(std::memory_order_relaxed);
    Copy& c = g_copies[h % kSlots];
    if (c.busy.load(std::memory_order_acquire)) {  // full: a copy a lap ago is still not done
        Copy now;
        now.dst = dst, now.src = src, now.size = size, now.mid = mid, now.also = also, now.with = with;
        now.piece = piece;
        run(now);
        g_stats.inline_bytes += size; row_add(RowSum::InlineBytes, size);
        return;
    }
    c.dst = dst, c.src = src, c.size = size, c.mid = mid, c.also = also, c.with = with, c.piece = piece;
    c.busy.store(true, std::memory_order_relaxed);
    g_pending.fetch_add(1, std::memory_order_relaxed);
    g_head.store(h + 1, std::memory_order_seq_cst);
    g_stats.queued++, g_stats.queued_bytes += size;
    if (!g_lo || src < g_lo) g_lo = src;
    if (src + size > g_hi) g_hi = src + size;
    g_unannounced += size;
    if (g_unannounced < (g_lazy.load(std::memory_order_relaxed) ? kLazyWakeBytes : kWakeBytes)) return;
    const uint32_t asleep = g_asleep.load(std::memory_order_seq_cst);
    // One awake that keeps up is enough: waking the others for every 64 KB, to find the queue empty and sleep again, cost
    // the replay thread ~5% (a futex call each). One about to sleep looks at the queue once more first.
    if (asleep && (asleep >= copy_threads() || h + 1 >= g_tail.load(std::memory_order_relaxed) + kBacklog)) {
        g_stats.wakes++;
        g_unannounced = 0;
        { std::lock_guard lk(g_lock); }  // pairs with the sleeper's check of the queue
        g_cv.notify_one();
    }
}

}  // namespace

void copy_lazy(bool on) { g_lazy.store(on, std::memory_order_relaxed); }

uint32_t copy_threads() {
    static const uint32_t n = [] {
        const uint32_t cores = std::thread::hardware_concurrency();
        const char* e = std::getenv("NX_COPY_THREADS");
        uint32_t k = 0;
        if (e && *e >= '0' && *e <= '9') {
            k = uint32_t(std::clamp(std::atoi(e), 0, 4));
        } else {
#if defined(__ANDROID__)
            k = cores >= 6 ? 2 : 0;
#endif
        }
        for (uint32_t i = 0; i < k; i++) std::thread(helper).detach();
        log("nvn: upload copies on %u helper threads (%u cores, NX_COPY_THREADS)", k, cores);
        return k;
    }();
    return n;
}

void copy_async(uint8_t* dst, const uint8_t* src, uint64_t size) {
    if (size <= kSmall || !copy_threads()) {
        std::memcpy(dst, src, size);
        g_stats.inline_bytes += size; row_add(RowSum::InlineBytes, size);
        return;
    }
    while (size > kPiece + kPiece / 2) {
        queue(dst, src, kPiece);
        dst += kPiece, src += kPiece, size -= kPiece;
    }
    queue(dst, src, size);
}

void copy_async_kept(uint8_t* dst, uint8_t* mid, uint8_t* also, const uint8_t* src, uint64_t size) {
    const bool here = size <= kSmall || !copy_threads();
    for (uint64_t at = 0; at < size;) {
        const uint64_t n = size - at > kPiece + kPiece / 2 ? kPiece : size - at;
        if (here) {
            std::memcpy(mid + at, src + at, n);
            std::memcpy(dst + at, mid + at, n);
            if (also) std::memcpy(also + at, mid + at, n);
            g_stats.inline_bytes += n; row_add(RowSum::InlineBytes, n);
        } else {
            queue(dst + at, src + at, n, mid + at, also ? also + at : nullptr);
        }
        at += n;
    }
}

bool copy_same(const uint8_t* a, const uint8_t* b, uint64_t size) {
    if (size < 2 * kPiece || !copy_threads()) return std::memcmp(a, b, size) == 0;
    g_differs.store(false, std::memory_order_relaxed);
    const uint64_t first = g_head.load(std::memory_order_relaxed);
    for (uint64_t at = 0; at < size; at += kPiece)
        queue(nullptr, a + at, std::min(kPiece, size - at), nullptr, nullptr, b + at);
    const uint64_t last = g_head.load(std::memory_order_relaxed);
    // What is queued before the pieces has to be done anyway; the loop takes those copies too. A slot of [first, last)
    // is not filled again before this returns (one producer).
    for (uint64_t k = std::max(first, last > kSlots ? last - kSlots : 0); k < last; k++)
        for (uint32_t spins = 0; g_copies[k % kSlots].busy.load(std::memory_order_acquire); spins++) {
            if (take_one()) continue;
            if (spins < 4096) relax();
            else plat::yield();
        }
    return !g_differs.load(std::memory_order_relaxed);
}

uint32_t copy_pieces(uint64_t size) { return uint32_t((size + kPiece - 1) / kPiece); }

static void hashed(uint8_t* dst, const uint8_t* src, uint64_t size, PieceHash* pieces) {
    const bool here = size <= kSmall || !copy_threads();
    for (uint64_t at = 0; at < size; at += kPiece, pieces++) {
        const uint64_t n = std::min(kPiece, size - at);
        uint8_t* const to = dst ? dst + at : nullptr;
        if (!here) {
            queue(to, src + at, n, nullptr, nullptr, nullptr, pieces);
            continue;
        }
        Copy now;
        now.dst = to, now.src = src + at, now.size = n, now.piece = pieces;
        run(now);
        g_stats.inline_bytes += n; row_add(RowSum::InlineBytes, n);
    }
}

void copy_async_hashed(uint8_t* dst, const uint8_t* src, uint64_t size, PieceHash* pieces) { hashed(dst, src, size, pieces); }
void copy_check(const uint8_t* src, uint64_t size, PieceHash* pieces) { hashed(nullptr, src, size, pieces); }
void copy_on_difference(void (*repair)()) { g_repair = repair; }

void copy_differing(uint8_t* dst, const uint8_t* src, uint64_t size, PieceHash* pieces) {
    for (uint64_t at = 0; at < size; at += kPiece, pieces++)
        if (pieces->differs) pieces->hash = hash_through(dst + at, src + at, std::min(kPiece, size - at));
}

static void join_queued();

void copy_join() {
    if (g_lo) join_queued();  // else nothing was queued since the last join
    if (g_marked.exchange(false, std::memory_order_acquire) && g_repair) g_repair();
}

static void join_queued() {
    const uint64_t t0 = plat::monotonic_ns();
    while (take_one()) {
    }
    for (uint32_t spins = 0; g_pending.load(std::memory_order_acquire); spins++) {
        if (spins < 4096) relax();
        else plat::yield();  // a helper lost its core in the middle of a copy
    }
    g_lo = g_hi = nullptr, g_unannounced = 0;
    const uint64_t ns = plat::monotonic_ns() - t0;
    g_stats.joins++, g_stats.join_ns += ns;
    row_add(RowSum::JoinNs, ns);
}

void copy_before_write(const uint8_t* p, uint64_t size) {
    // A check that found other bytes is dealt with before they are written over (copy_join).
    const auto repair_first = [] { if (g_marked.load(std::memory_order_acquire)) copy_join(); };
    if (size) repair_first();
    if (!g_lo || !size || p >= g_hi || p + size <= g_lo) return;
    if (!g_pending.load(std::memory_order_acquire)) return repair_first();
    const uint64_t h = g_head.load(std::memory_order_relaxed);
    g_oldest = std::max(g_oldest, h > kSlots ? h - kSlots : 0);
    while (g_oldest < h && !g_copies[g_oldest % kSlots].busy.load(std::memory_order_acquire)) g_oldest++;
    for (uint64_t k = g_oldest; k < h; k++) {
        const Copy& c = g_copies[k % kSlots];
        if (c.busy.load(std::memory_order_acquire) && c.src < p + size && c.src + c.size > p) {
            g_stats.before_writes++;
            copy_join();
            return;
        }
    }
    repair_first();
}

void copy_log(uint64_t frames) {
    const uint64_t helped = g_helped_bytes.exchange(0), ns = g_helper_ns.exchange(0);
    if (g_stats.queued && frames) {
        const double f = double(frames);
        log("nvn: upload copies per frame: %.2f MB queued in %.0f copies (%.2f MB done by the helpers in %.2f ms of "
            "their time), %.2f MB copied by the replay itself; %.1f joins, %.2f ms, %.1f before a guest write, %.1f wakes",
            double(g_stats.queued_bytes) / 1e6 / f, double(g_stats.queued) / f, double(helped) / 1e6 / f,
            double(ns) / 1e6 / f, double(g_stats.inline_bytes) / 1e6 / f, double(g_stats.joins) / f,
            double(g_stats.join_ns) / 1e6 / f, double(g_stats.before_writes) / f,
            double(g_stats.wakes) / f);
    }
    g_stats = {};
}

}  // namespace nx::nvn
