// Per-submit upload reuse (docs/nvn/DEBUG.md #30). A draw's buffers are copied from guest memory into the upload
// ring when it is replayed; the same camera block, scene constants and vertex buffers were copied again for every
// draw that bound them (~130 KB per draw, 50-70 MB per frame). Within one submit guest memory only changes through
// inline uniform updates (UpdateUniformBuffer, which invalidates what it overlaps) and compute results (ranges a
// dispatch writes are read from their written copy, nvn_written.cpp, and invalidated here): a copy made once can
// serve every later draw of the submit that binds the same bytes.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "nvn_address_map.h"
#include "nvn_copy_threads.h"
#include "nvn_draw_state.h"
#include "nvn_index_ahead.h"

namespace nx::nvn {
uint64_t hash_memory(const uint8_t* p, uint64_t size);  // nvn_sampler.cpp
}

namespace nx::nvn::replay {

namespace {

struct Entry {
    uint64_t size = 0, padded = 0;
    Upload upload;
    IndexSpan span;  // of an index buffer, once a draw worked it out (dedup_index_span)
};
// By host address; several sizes of one address are rare, so the latest one is kept.
AddressMap<Entry>& g_copies = *new AddressMap<Entry>;  // never destroyed: a replay may run when the process ends
// Those of more than kBig bytes again (address -> size): how far before a written range an entry may begin that still
// reaches into it is then known for all the others.
constexpr uint64_t kBig = 64 << 10;
AddressMap<uint64_t>& g_big = *new AddressMap<uint64_t>;
uint64_t g_big_most = 0;
uint64_t g_saved = 0, g_copied = 0, g_covered = 0;  // g_covered: of g_saved, parts of a bigger copy

// In front of the map (a search per bound buffer of every draw, and most are hits): a slot per address hash that
// points to the address's entry in g_copies (its values stay where they are): dedup_invalidate clears the slot of
// each entry it erases, dedup_reset starts a new generation.
// It holds what a hit needs of the entry: the entries lie anywhere in a few hundred KB, and reading one was a cache miss
// for nearly every buffer of every draw.
struct alignas(64) Front {
    const uint8_t* p = nullptr;
    uint64_t generation = 0;
    Entry* entry = nullptr;
    uint64_t size = 0, padded = 0;
    Upload upload;
    Front() = default;
    Front(const uint8_t* at, uint64_t gen, Entry* e)
        : p(at), generation(gen), entry(e), size(e->size), padded(e->padded), upload(e->upload) {}
};
static_assert(sizeof(Front) == 64);
Front g_front[4096];
uint64_t g_generation = 1;
Front& front_of(const uint8_t* p) { return g_front[(uintptr_t(p) >> 4 ^ uintptr_t(p) >> 14) & 4095]; }

// p's entry, through the front.
Entry* entry_at(const uint8_t* p) {
    Front& f = front_of(p);
    if (f.generation == g_generation && f.p == p) return f.entry;
    Entry* e = g_copies.find(p);
    if (e) f = Front(p, g_generation, e);
    return e;
}

void remember(const uint8_t* p, const Entry& e) {
    front_of(p) = Front(p, g_generation, g_copies.put(p, e));
    if (e.size > kBig) g_big.put(p, e.size), g_big_most = std::max(g_big_most, e.size);
    else if (!g_big.empty()) g_big.erase(p);
}

// NX_UPLOAD_STATS: bytes copied per kind, and of those the bytes equal to the last copy of the same address and size.
struct KindStats {
    uint64_t copies = 0, bytes = 0, same = 0;
};
KindStats g_kind[kUploadKinds];
std::unordered_map<const uint8_t*, std::pair<uint64_t, uint64_t>> g_last_hash;  // address -> (size, hash)
struct VertexSource {
    uint64_t bytes = 0, copies = 0, size = 0;
};
std::unordered_map<const uint8_t*, VertexSource> g_vertex_by_addr;

bool upload_stats_on() {
    static const bool on = std::getenv("NX_UPLOAD_STATS") != nullptr;
    return on;
}

void count_copy(const uint8_t* p, uint64_t size) {
    KindStats& k = g_kind[g_upload_kind < kUploadKinds ? g_upload_kind : kUploadOther];
    k.copies++, k.bytes += size;
    const uint64_t h = hash_memory(p, size);
    auto& last = g_last_hash[p];
    if (last.first == size && last.second == h) k.same += size;
    last = {size, h};
    if (g_upload_kind == kUploadVertex) {  // which vertex buffers the bytes come from (top list in dedup_log)
        auto& v = g_vertex_by_addr[p];
        v.bytes += size, v.copies++, v.size = size;
    }
}

// The speed test's samples (perf_compare_uploads): what of a frame's copies the frame before copied too, from the same
// address with the same size and bytes. That part would not have to be copied again if we knew. Hashing it all takes a few
// milliseconds, in three submits of every 600.
struct Sample {
    struct Kind {
        uint64_t bytes = 0, same = 0, changed = 0;  // changed: the same place and size, other bytes
    } kinds[kUploadKinds];
    std::unordered_map<const uint8_t*, std::pair<uint64_t, uint64_t>> before, now;  // address -> (size, hash)
    int at = 0;
} g_sample;

void sample_copy(const uint8_t* p, uint64_t size) {
    const uint64_t h = hash_memory(p, size);
    g_sample.now[p] = {size, h};
    if (g_sample.at < 2) return;
    Sample::Kind& k = g_sample.kinds[g_upload_kind < kUploadKinds ? g_upload_kind : kUploadOther];
    k.bytes += size;
    if (auto it = g_sample.before.find(p); it != g_sample.before.end() && it->second.first == size)
        (it->second.second == h ? k.same : k.changed) += size;
}

}  // namespace

void dedup_sample_submit() {
    const int was = g_sample.at;
    g_sample.at = perf_compare_uploads();
    if (was) g_sample.before.swap(g_sample.now), g_sample.now.clear();
    if (g_sample.at || !was) return;
    static const char* names[kUploadKinds] = {"other", "vertices", "indices", "uniforms and storage"};
    for (int n = 0; n < kUploadKinds; n++)
        if (const Sample::Kind& k = g_sample.kinds[n]; k.bytes)
            log("nvn: uploads against the frame before: %s: %.2f MB per frame, %.0f%% the same bytes from the same place, "
                "%.0f%% other bytes there, the rest from new places", names[n], double(k.bytes) / 2e6,
                100.0 * double(k.same) / double(k.bytes), 100.0 * double(k.changed) / double(k.bytes));
    g_sample = Sample{};
}

UploadKind g_upload_kind = kUploadOther;

Upload dedup_upload(const uint8_t* p, uint64_t size, uint64_t padded, uint64_t align) {
    if (!p || !size) {
        Upload u = upload_alloc(padded, align);
        std::memset(u.ptr, 0, padded);
        return u;
    }
    frame_guest_read(p, size, kReadDedup);  // deferred write-backs over these bytes land first (nvn_frames.cpp)
    static const bool off = std::getenv("NX_NO_DEDUP") != nullptr;  // bisecting: a fresh copy every time
    const Entry* e = nullptr;
    if (const Front& f = front_of(p); f.generation == g_generation && f.p == p) {
        if (f.size == size && f.padded == padded && !off && f.upload.offset % align == 0) {
            g_saved += padded;
            return f.upload;
        }
        e = f.entry;
    }
    AddressMap<Entry>::Place at;  // the first entry at p or after it, looked for once
    bool looked = false;
    const auto look = [&] {
        if (!looked) at = g_copies.lower_bound(p), looked = true;
        return at;
    };
    if (!e)
        if (look() != g_copies.end() && g_copies.key(at) == p) {
            Entry* found = &g_copies.value(at);
            e = found, front_of(p) = Front(p, g_generation, found);
        }
    if (off) e = nullptr;
    if (e && e->size == size && e->padded == padded && e->upload.offset % align == 0) {
        g_saved += padded;
        return e->upload;
    }
    // Vertices: a copy that holds more than these bytes serves as well (nothing reads past what a draw fetches). NieR's
    // draws fetch overlapping parts of the same pools. The map keeps the bigger copy.
    if (!off && g_upload_kind == kUploadVertex) {
        // p has an entry (of another size): that one, else the one before
        if (e || look() != g_copies.begin()) {
            const auto place = e ? at : g_copies.prev(at);
            const Entry& big = e ? *e : g_copies.value(place);
            const uint64_t in = e ? 0 : uint64_t(p - g_copies.key(place));
            if (in + size <= big.size && (big.upload.offset + in) % align == 0) {
                g_saved += padded, g_covered += padded;
                return {big.upload.buffer, big.upload.offset + in, big.upload.ptr + in};
            }
        }
    }
    Upload u;
    if (g_upload_kind != kUploadOther && cache_upload(p, size, padded, align, u)) {  // nvn_buffer_cache.cpp
        remember(p, {size, padded, u});
        return u;
    }
    u = upload_alloc(padded, align);  // may start over with an empty map (dedup_reset: the ring was full)
    copy_async(u.ptr, p, size);  // helper threads (nvn_copy_threads.cpp): u.ptr must not be read before copy_join
    if (padded > size) std::memset(u.ptr + size, 0, padded - size);
    if (upload_stats_on()) count_copy(p, size);
    if (g_sample.at) sample_copy(p, size);
    remember(p, {size, padded, u});
    g_copied += padded;
    return u;
}

// Parts of a vertex pool at their own places in one allocation, for draws whose copy lies too near a buffer's start to be
// bound at (offset - from). Each of those draws used to take [0, end) of the pool for itself: many MB for a few KB of
// vertices. In a spill buffer, where every offset is small, that filled buffer after buffer (scene loads on the Thor,
// and 20 GB in 60 frames with NX_BUFFER_CACHE=1).
struct Sparse {
    Upload upload;  // the pool's first byte
    uint64_t extent = 0;
    std::vector<std::pair<uint64_t, uint64_t>> filled;  // [from, end) of the pool, copied
};
static std::unordered_map<const uint8_t*, Sparse> g_sparse;  // by the pool's address, this submit's

bool sparse_upload(const uint8_t* pool, uint64_t size, uint64_t from, uint64_t end, bool make, Upload& out) {
    auto it = g_sparse.find(pool);
    if (it == g_sparse.end() || it->second.extent < end) {
        if (!make) return false;
        const uint64_t extent = size <= (16ull << 20) ? size : end;  // room for the pool's other draws
        const Upload u = upload_alloc((extent + 15) & ~15ull, 16);
        it = g_sparse.insert_or_assign(pool, Sparse{u, extent, {}}).first;
    }
    Sparse& s = it->second;
    out = s.upload;
    for (const auto& [lo, hi] : s.filled)
        if (lo <= from && end <= hi) return true;
    frame_guest_read(pool + from, end - from, kReadVertex);
    copy_async(s.upload.ptr + from, pool + from, end - from);
    s.filled.push_back({from, end});
    return true;
}

// The lowest and highest index of an index buffer, kept with its copy: a mesh is drawn by several passes (depth, shadow,
// colour), and each read all of its indices again. The copy is dropped when the guest's bytes change, and this with it.
const IndexSpan* dedup_index_span(const uint8_t* p, uint64_t size, uint32_t index_bytes) {
    const Entry* e = entry_at(p);
    return e && e->size == size && e->span.index_bytes == index_bytes ? &e->span : nullptr;
}

void dedup_note_index_span(const uint8_t* p, uint64_t size, const IndexSpan& span) {
    if (Entry* e = entry_at(p); e && e->size == size) e->span = span;
}

void dedup_reset() {
    g_copies.clear(), g_big.clear();
    g_big_most = 0, g_sparse.clear(), g_generation++;
}

void dedup_invalidate(const uint8_t* p, uint64_t size) {
    index_ahead_wrote(p, size);
    if (!g_sparse.empty())  // earlier draws keep the old bytes: later ones get an allocation of their own
        std::erase_if(g_sparse, [&](const auto& s) { return s.first < p + size && s.first + s.second.extent > p; });
    const auto drop = [](const uint8_t* at) {
        if (Front& f = front_of(at); f.p == at) f.generation = 0;
    };
    // Entries starting before p may still reach into it: look back as far as one of them can. (It used to be 64 MB, that
    // is over nearly every copy of the submit, for each counter report and inline update.)
    for (auto at = g_copies.lower_bound(p + size); at != g_copies.begin();) {
        at = g_copies.prev(at);
        const uint8_t* const from = g_copies.key(at);
        const uint64_t bytes = g_copies.value(at).size;
        if (from + kBig <= p) break;  // the big ones are below
        if (from + bytes <= p) continue;
        drop(from);
        if (bytes > kBig) g_big.erase(from);
        at = g_copies.erase(at);
    }
    for (auto at = g_big.lower_bound(p + size); at != g_big.begin();) {
        at = g_big.prev(at);
        const uint8_t* const from = g_big.key(at);
        if (from + g_big_most <= p) break;
        if (from + g_big.value(at) <= p) continue;
        drop(from), g_copies.erase(from);
        at = g_big.erase(at);
    }
}

// c[0], the NVN driver's constants, as far as shaders read them (docs/nvn/TRANSLATOR.md): buffer descriptors
// {u64 GPU address; u32 size} of what is bound, which compute shaders search to find the buffer an address falls in
// (they wrote garbage with a zero table), and the maximum point size.
std::array<uint8_t, 0x1000> driver_constants(ShaderStage stage, int st) {
    std::array<uint8_t, 0x1000> c0{};
    auto put = [&](uint32_t at, const Range& r) {
        if (at + 12 > c0.size()) return;
        std::memcpy(c0.data() + at, &r.address, 8);
        uint32_t size = uint32_t(std::min<uint64_t>(r.size, 0xFFFFFFFFu));
        std::memcpy(c0.data() + at + 8, &size, 4);
    };
    if (stage == ShaderStage::Compute) {
        for (int n = 0; n < 16; n++) put(0x210 + 0x10 * n, g_state.uniforms[st][n]);
        for (int n = 0; n < 16; n++) put(0x310 + 0x10 * n, g_state.storage[st][n]);
    } else {
        int hw = stage == ShaderStage::Fragment ? 4 : 0;  // Maxwell stage numbers: vertex 0, fragment 4
        for (int n = 0; n < 16; n++) put(0x110 + 0x100 * hw + 0x10 * n, g_state.storage[st][n]);
        float max_point = 64.0f;
        std::memcpy(c0.data() + 0x610, &max_point, 4);
    }
    return c0;
}

void dedup_log() {
    if (g_copied + g_saved)
        log("nvn: uploads copied %.1f MB, reused %.1f MB (%.1f MB as parts of a bigger copy)", double(g_copied) / 1e6,
            double(g_saved) / 1e6, double(g_covered) / 1e6);
    g_copied = g_saved = g_covered = 0;
    static const char* names[kUploadKinds] = {"other", "vertex", "index", "uniform/storage"};
    for (int k = 0; k < kUploadKinds; k++) {
        KindStats& s = g_kind[k];
        if (s.copies)
            log("nvn: uploads of %s: %llu copies, %.1f MB, %.0f%% the same as their last copy", names[k],
                (unsigned long long)s.copies, double(s.bytes) / 1e6, 100.0 * double(s.same) / double(s.bytes));
        s = {};
    }
    if (!g_vertex_by_addr.empty()) {
        std::vector<std::pair<const uint8_t*, VertexSource>> top(g_vertex_by_addr.begin(), g_vertex_by_addr.end());
        std::sort(top.begin(), top.end(), [](const auto& x, const auto& y) { return x.second.bytes > y.second.bytes; });
        for (size_t k = 0; k < top.size() && k < 8; k++)
            log("nvn: vertex source #%zu at %llx: %.1f MB in %llu copies (last %llu bytes)", k,
                (unsigned long long)uintptr_t(top[k].first), double(top[k].second.bytes) / 1e6,
                (unsigned long long)top[k].second.copies, (unsigned long long)top[k].second.size);
        log("nvn: vertex sources: %zu addresses", top.size());
        g_vertex_by_addr.clear();
    }
}

}  // namespace nx::nvn::replay
