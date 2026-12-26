// nvn_dedup.cpp: random draws over a few vertex pools, with guest writes between them, as a submit replays them. Every
// upload must hold the guest's bytes from the moment of its draw, until the GPU is done with the submit, up to two submits
// later. With helpers (NX_COPY_THREADS), as on a device; the second half with NX_KEEP_UPLOADS (nvn_kept_uploads.cpp).
//   g++ -std=c++20 -O1 -g -pthread -Iruntime/include -Iruntime/src -Iruntime/src/nvn -I<Vulkan headers> tests/dedup_test.cpp
//       runtime/src/nvn/nvn_dedup.cpp runtime/src/nvn/nvn_copy_threads.cpp runtime/src/nvn/nvn_index_ahead.cpp
//       runtime/src/nvn/nvn_kept_uploads.cpp -o dedup_test
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>
#include <vector>

#include "nvn_copy_threads.h"
#include "nvn_draw_state.h"
#include "nvn_index_range.h"

namespace nx {
void log(const char* fmt, ...) {
    va_list a;
    va_start(a, fmt);
    std::vprintf(fmt, a);
    std::printf("\n");
    va_end(a);
}
namespace plat {
void yield() { std::this_thread::yield(); }
void set_thread_name(const char*) {}
void place_fast_cores() {}
void place_middle_cores() {}
uint64_t monotonic_ns() {
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
}
}  // namespace plat
namespace nvn {
static std::vector<uint8_t> g_memory(256 << 20);
static uint64_t g_used = 0;
MemoryPool* pool_at_gpu(uint64_t, uint64_t*) { return nullptr; }
std::shared_ptr<CmdList> command_list(uint64_t) { return nullptr; }
uint32_t index_size(uint32_t type) { return type == 0 ? 1 : type == 1 ? 2 : 4; }
uint64_t hash_memory(const uint8_t*, uint64_t) { return 0; }
static bool g_keep = false;
bool perf_keep_uploads() { return g_keep; }
bool g_trust = false;
bool perf_keep_trusted() { return g_trust; }
bool async_gpu() { return true; }
struct Want {
    const uint8_t* at;
    std::vector<uint8_t> bytes;
};
struct Submit {
    uint64_t serial;
    std::vector<Want> wants;
};
static std::vector<Submit> g_flying;  // the GPU "reads" when it is waited for
static uint64_t g_serial = 0, g_done = 0;
uint64_t frame_recording_serial() { return g_serial + 1; }
uint64_t frame_completed() { return g_done; }
void frame_wait_submits(uint64_t serial) {
    while (!g_flying.empty() && g_flying.front().serial <= serial) {
        for (const Want& w : g_flying.front().wants)
            if (std::memcmp(w.at, w.bytes.data(), w.bytes.size()) != 0)
                std::printf("submit %d: a draw does not have its bytes\n", int(g_flying.front().serial)), std::exit(1);
        g_done = g_flying.front().serial;
        g_flying.erase(g_flying.begin());
    }
}
void frame_guest_read(const uint8_t*, uint64_t, int) {}
Upload upload_alloc(uint64_t size, uint64_t align) {
    g_used = (g_used + align - 1) & ~(align - 1);
    Upload u{VK_NULL_HANDLE, g_used, g_memory.data() + g_used};
    g_used += size;
    if (g_used > g_memory.size()) std::printf("the test's memory is full\n"), std::exit(1);
    return u;
}
bool kept_block(VkBuffer& buffer, uint8_t*& ptr) {
    static uintptr_t n = 0;
    buffer = (VkBuffer)(++n);
    ptr = new uint8_t[kKeptBlock];
    return true;
}
namespace replay {
State g_state;
bool cache_upload(const uint8_t*, uint64_t, uint64_t, uint64_t, Upload&) { return false; }
}  // namespace replay
}  // namespace nvn
}  // namespace nx

using namespace nx::nvn;
using namespace nx::nvn::replay;

int main() {
    std::mt19937 rng(7);
    constexpr uint64_t kPool = 2 << 20, kPools = 3;
    std::vector<uint8_t> guest(kPool * kPools);
    for (auto& b : guest) b = uint8_t(rng());
    std::vector<std::pair<uint64_t, uint64_t>> scene;  // draws every submit makes: (offset in the guest's memory, bytes)
    for (int k = 0; k < 150; k++) scene.push_back({rng() % 180 * 32768, 1 + rng() % (rng() % 4 ? 20000 : 300000)});
    uint64_t sparse = 0, draws = 0, spans = 0;
    for (int submit = 0; submit < 1200; submit++) {
        g_keep = submit >= 600;
        if (g_serial >= 2) frame_wait_submits(g_serial - 1 - rng() % 2);
        // One submit of four starts at the memory's start, where a draw's copy cannot be bound at (offset - from).
        g_used = uint64_t(submit % 4) << 26;
        dedup_reset(), kept_begin_submit();
        // The game writes between submits, and nobody is told.
        if (rng() % 8 == 0) guest[rng() % guest.size()]++;
        std::vector<Want> wants;
        for (int part = 0; part < 2; part++) {
        for (size_t k = 0; k < scene.size(); k++) {
            const auto [at, bytes] = scene[k];
            const uint8_t* p = guest.data() + at;
            g_upload_kind = k % 3 ? kUploadVertex : kUploadIndex;
            const uint64_t from = k % 3 ? at % kPool : 0;
            const Upload u = dedup_upload(p, bytes, (bytes + 15) & ~15ull, 16, from);
            wants.push_back({u.ptr, {p, p + bytes}});
        }
        for (int d = 0; d < 60; d++, draws++) {
            const uint8_t* pool = guest.data() + rng() % kPools * kPool;
            if (rng() % 8 == 0) {  // UpdateUniformBuffer
                uint8_t* p = const_cast<uint8_t*>(pool) + rng() % (kPool - 256);
                copy_before_write(p, 256);
                std::memset(p, int(rng()), 256);
                dedup_invalidate(p, 256);
            }
            const uint64_t from = rng() % 24 * 65536 & ~255ull, end = from + 1 + rng() % (rng() % 4 ? 9000 : 300000);
            Upload u;  // as draw_inputs does
            g_upload_kind = kUploadVertex;
            if (!sparse_upload(pool, kPool, from, end, false, u)) {
                u = dedup_upload(pool + from, end - from, (end - from + 15) & ~15ull, 16);
                if (u.offset >= from) u.offset -= from, u.ptr -= from;
                else sparse_upload(pool, kPool, from, end, true, u);
            } else {
                sparse++;
            }
            // An index buffer and its span, as draw_inputs_shared keeps them.
            {
                const uint8_t* at = pool + (rng() % 40) * 32768;
                const uint64_t bytes = (rng() % 4 ? 200 : 100000) + (rng() % 2) * 2;
                IndexSpan now{2};
                now.any = index_range(at, uint32_t(bytes / 2), 2, now.lo, now.hi);
                g_upload_kind = kUploadIndex;
                const IndexSpan* known = dedup_index_span(at, bytes, 2);
                if (known && (known->lo != now.lo || known->hi != now.hi || known->any != now.any))
                    return std::printf("submit %d: an old index span\n", submit), 1;
                spans += known != nullptr;
                const Upload x = dedup_upload(at, bytes, bytes, 16);
                if (!known) dedup_note_index_span(at, bytes, now);
                wants.push_back({x.ptr, {at, at + bytes}});
            }
            g_upload_kind = kUploadOther;
            if (u.offset % 16 || (!u.buffer && u.ptr != g_memory.data() + u.offset)) return std::printf("a wrong place\n"), 1;
            wants.push_back({u.ptr + from, {pool + from, pool + end}});
        }
        copy_join();  // before each part is queued
        }
        g_flying.push_back({++g_serial, std::move(wants)});
    }
    frame_wait_submits(g_serial);
    dedup_log(), kept_log();
    // NX_KEEP_UPLOADS=2: a change shows within three submits, and at once when the submit before did not draw it. The
    // GPU's view is compared here, not by frame_wait_submits.
    g_trust = true;
    std::vector<std::vector<uint8_t>> meshes(8, std::vector<uint8_t>(50000, 1));
    int late = 0, unchecked = 0;
    for (int submit = 0; submit < 4000; submit++) {
        auto& mesh = meshes[size_t(submit / 500)];  // one that changed is not kept for a while
        const int round = submit / 500, at = submit % 500;
        g_used = 0;
        dedup_reset(), kept_begin_submit();
        const bool skipped = round % 2 && at == 200;  // the odd ones are not drawn while they change
        if (at == 200 + (round % 2 ? 0 : round / 2)) mesh[submit % mesh.size()]++, late = 0;
        if (skipped) {  // one without the mesh
            g_serial++;
            continue;
        }
        g_upload_kind = kUploadVertex;
        const Upload u = dedup_upload(mesh.data(), mesh.size(), mesh.size(), 16, 0);
        copy_join();
        ++g_serial;
        if (std::memcmp(u.ptr, mesh.data(), mesh.size()) == 0) { late = 0; continue; }
        unchecked++;
        if (++late > 3 || round % 2) return std::printf("submit %d: an old copy %d times\n", submit, late), 1;
    }
    kept_log();
    if (!unchecked) return std::printf("every copy was checked\n"), 1;
    std::printf("ok: %llu draws, %llu from a shared pool copy, %llu known index spans\n", (unsigned long long)draws,
                (unsigned long long)sparse, (unsigned long long)spans);
    return 0;
}
