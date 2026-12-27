// Vertex and index copies kept from frame to frame (NX_KEEP_UPLOADS=1, the launcher's "Reuse unchanged geometry"). In
// NieR's busy scenes 30-50 MB of them are copied per frame, and 95-100% of it is what the frame before copied from the
// same address (measured on a Thor, docs/nvn/android-perf/THOR-2612.md): 7-9 ms of the copy helpers' time per frame,
// writing uncached memory.
//
// A range that held the same bytes in two submits in a row gets a copy of its own, outside the ring. A later draw that
// asks for it is given that copy at once, and a copy helper reads the guest's bytes and compares their hash with the one
// taken while the copy was made (nvn_copy_threads.cpp): about half the memory traffic, and none of it uncached.
// Everything queued is joined before the GPU is given commands that read it, so a difference is known in time: then the
// submits before this one that read the copy are waited for, the changed pieces are copied again (repair), and the
// range goes back to the ring for a while. That wait should be rare: data that changes does not get here.
//
// NX_KEEP_UPLOADS=2 checks less: a copy found right kTrusted times in a row is checked in one submit of four from then
// on, and one found right kProven times (some 15 s of being drawn all the time) in one of eight, so a change may be seen up to
// three or seven submits late. In a whole session on a Thor (log 31) no kept copy ever changed; the log counts those that do.
// Every copy is checked again for a while after one did change, and any that the submit before did not draw (its memory may
// have been given to something else since).
//
// Nothing relies on being told about guest writes, unlike page protection, which also makes system calls that write into
// a protected page fail (a file read into a pool). The older NX_BUFFER_CACHE hashed on the replay thread, and its copies
// lay too near a buffer's start: a draw binds a vertex pool at (offset - from), so a copy needs `from` bytes before it.
// Here vertices are placed from the end of a block down, and everything else from its start up.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

#include "nvn_copy_threads.h"
#include "nvn_draw_state.h"

namespace nx::nvn {
uint64_t frame_recording_serial();  // nvn_frames.cpp
}

namespace nx::nvn::replay {

namespace {

constexpr uint64_t kAlign = 256;
constexpr uint64_t kLeast = 4096;         // smaller ones the replay copies itself, for about what a look here costs
constexpr uint64_t kMost = 8ull << 20;
constexpr uint64_t kStale = 600;          // submits without a draw that asks for it: forgotten
constexpr uint64_t kStaleWhenFull = 30;
constexpr uint64_t kChangedWait = 600;    // submits in the ring after the bytes changed; doubled each time
constexpr uint64_t kFullWait = 60;
constexpr uint32_t kTrusted = 60, kProven = kTrusted + 210;
constexpr uint64_t kWary = 120;           // submits, after a change

struct Slot {
    uint32_t block = 0;
    uint64_t offset = 0, size = 0;  // size 0: none
};

struct Key {
    const uint8_t* p;
    uint64_t size;
    bool operator==(const Key&) const = default;
};
struct KeyHash {
    size_t operator()(const Key& k) const {
        uint64_t h = (uint64_t(uintptr_t(k.p)) ^ k.size << 40) * 0x9E3779B97F4A7C15ull;
        return size_t(h ^ h >> 32);
    }
};

struct Entry {
    std::unique_ptr<PieceHash[]> pieces;  // written by the helpers until the join
    uint32_t copies = 0;                  // made in a row with hashes; a slot after two that were the same
    uint32_t changes = 0;
    uint32_t right = 0;                   // checks passed since the slot was filled
    uint64_t padded = 0;
    Slot slot;
    uint64_t asked = 0, until = 0;        // submits (g_submits): the last that asked, and in the ring until this one
    uint64_t bound = 0, bound_before = 0;  // serials of the last submits that read the slot
    // The one asked for after this one the last time. Only while its age is g_age: entries are erased.
    Entry* next = nullptr;
    uint64_t age = 0;
    Key key{};
};
std::unordered_map<Key, Entry, KeyHash>& g_entries = *new std::unordered_map<Key, Entry, KeyHash>;
Entry* g_last = nullptr;  // the last one asked for; none once entries are erased
uint64_t g_age = 1;
std::vector<std::pair<Key, Entry*>> g_checked;  // this submit's; a map's entries stay where they are

struct Block {
    VkBuffer buffer = VK_NULL_HANDLE;
    uint8_t* ptr = nullptr;
    std::map<uint64_t, uint64_t> free;  // offset -> size
};
std::vector<Block> g_blocks;
struct Retired {
    uint64_t serial;
    Slot slot;
};
std::vector<Retired> g_retired;
uint64_t g_submits = 1, g_used = 0, g_wary_until = 0;
bool g_full = false, g_no_memory = false;

struct {
    uint64_t trusted_bytes = 0, trusted_wrong = 0;
    uint64_t submits = 0, checked = 0, checked_bytes = 0, made = 0, repaired = 0, waits = 0, full = 0;
} g_count;

uint64_t budget() {
    static const uint64_t bytes = [] {
        const char* e = std::getenv("NX_KEEP_UPLOADS_MB");
        return uint64_t(std::clamp(e ? std::atoi(e) : 192, 0, 1024)) << 20;
    }();
    return bytes;
}

bool add_block() {
    if (g_no_memory || (g_blocks.size() + 1) * kKeptBlock > budget()) return false;
    Block b;
    if (!kept_block(b.buffer, b.ptr)) {
        g_no_memory = true;
        log("nvn: kept uploads: no memory for another %llu MB", (unsigned long long)(kKeptBlock >> 20));
        return false;
    }
    b.free[0] = kKeptBlock;
    g_blocks.push_back(std::move(b));
    return true;
}

// `size` bytes at an offset of `from` or more: the highest place for vertices, the lowest for the rest.
bool take(uint32_t n, uint64_t size, uint64_t from, bool high, Slot& out) {
    auto& free = g_blocks[n].free;
    const auto use = [&](std::map<uint64_t, uint64_t>::iterator it) {
        const uint64_t at = it->first, room = it->second, place = high ? at + room - size : at;
        if (room < size || place < from) return false;
        free.erase(it);
        if (place > at) free[at] = place - at;
        if (place + size < at + room) free[place + size] = at + room - place - size;
        out = {n, place, size}, g_used += size;
        return true;
    };
    if (high) {
        for (auto it = free.end(); it != free.begin();)
            if (use(--it)) return true;
    } else {
        for (auto it = free.begin(); it != free.end(); ++it)
            if (use(it)) return true;
    }
    return false;
}

bool alloc(uint64_t size, uint64_t from, bool high, Slot& out) {
    size = (size + kAlign - 1) & ~(kAlign - 1);
    for (uint32_t n = 0; n < g_blocks.size(); n++)
        if (take(n, size, from, high, out)) return true;
    return from + size <= kKeptBlock && add_block() && take(uint32_t(g_blocks.size() - 1), size, from, high, out);
}

void give_back(const Slot& s) {
    auto& free = g_blocks[s.block].free;
    auto it = free.emplace(s.offset, s.size).first;
    if (auto next = std::next(it); next != free.end() && it->first + it->second == next->first)
        it->second += next->second, free.erase(next);
    if (it != free.begin())
        if (auto before = std::prev(it); before->first + before->second == it->first)
            before->second += it->second, free.erase(it);
    g_used -= s.size;
}

// Its slot is free once the submits that read it are done.
void drop_slot(Entry& e) {
    if (e.slot.size) g_retired.push_back({e.bound, e.slot});
    e.slot = {}, e.copies = 0, e.right = 0;
}

void changed(Entry& e) {
    e.until = g_submits + (kChangedWait << std::min(e.changes, 6u));
    e.changes++;
}

uint32_t pieces_of(uint64_t size) { return copy_pieces(size); }

bool same_as_before(const Entry& e, uint64_t size) {
    for (uint32_t k = 0, n = pieces_of(size); k < n; k++)
        if (e.pieces[k].differs) return false;
    return true;
}

void clear_marks(Entry& e, uint64_t size) {
    for (uint32_t k = 0, n = pieces_of(size); k < n; k++) e.pieces[k].differs = false;
}

// From copy_join, when a check found other bytes: nothing that reads this submit's checked copies is queued yet.
void repair() {
    uint64_t serial = 0;
    for (const auto& [key, e] : g_checked)
        if (e->slot.size && !same_as_before(*e, key.size)) serial = std::max(serial, e->bound_before);
    frame_wait_submits(serial), g_count.waits++;
    g_wary_until = g_submits + kWary;
    for (const auto& [key, e] : g_checked) {
        if (!e->slot.size || same_as_before(*e, key.size)) continue;
        copy_differing(g_blocks[e->slot.block].ptr + e->slot.offset, key.p, key.size, e->pieces.get());
        g_count.trusted_wrong += e->right > kTrusted;
        drop_slot(*e), changed(*e);
        g_count.repaired++;
    }
}

}  // namespace

bool kept_upload(const uint8_t* p, uint64_t size, uint64_t padded, uint64_t align, uint64_t from, Upload& out) {
    if (size <= kLeast || padded > kMost || align > kAlign || !perf_keep_uploads()) return false;
    if (g_upload_kind != kUploadVertex && g_upload_kind != kUploadIndex) return false;
    static const bool hooked = (copy_on_difference(repair), true);
    (void)hooked;
    // Submits ask for much the same buffers in the same order, a draw or so apart: the one that followed the last one the last
    // time needs no search (the table's nodes were a cache miss each, 3% of the replay thread), and is in the cache by now.
    const Key key{p, size};
    Entry* found = g_last && g_last->age == g_age && g_last->next->key == key ? g_last->next : nullptr;
    if (!found) {
        found = &g_entries[key], found->key = key;
        if (g_last) g_last->next = found, g_last->age = g_age;
    }
    Entry& e = *found;
    g_last = &e;
    if (e.age == g_age)
        for (size_t at = 0; at < sizeof(Entry); at += 64) __builtin_prefetch(reinterpret_cast<const char*>(e.next) + at, 1);
    // Asked for again in one submit: the guest wrote it in between. Earlier draws read the slot as it was.
    if (e.asked == g_submits) return false;
    const bool drawn_before = e.asked + 1 == g_submits;
    e.asked = g_submits;
    if (g_submits < e.until) return false;
    if (e.padded != padded) drop_slot(e), e.padded = padded;
    if (e.slot.size) {
        if (e.slot.offset < from) return false;
        e.bound_before = e.bound, e.bound = frame_recording_serial();
        g_count.checked++, g_count.checked_bytes += size;
        if (e.right >= kTrusted && drawn_before && g_submits >= g_wary_until && perf_keep_trusted() &&
            (g_submits + (uintptr_t(p) >> 8)) % (e.right >= kProven ? 8 : 4)) {
            g_count.trusted_bytes += size;
        } else {
            g_checked.push_back({{p, size}, &e});
            clear_marks(e, size);  // the copy into the slot may have found newer bytes than the one before it
            copy_check(p, size, e.pieces.get());
            e.right++;  // taken back by repair (drop_slot) when it was not
        }
        const Block& b = g_blocks[e.slot.block];
        out = {b.buffer, e.slot.offset, b.ptr + e.slot.offset};
        return true;
    }
    if (!e.pieces) e.pieces = std::make_unique<PieceHash[]>(pieces_of(size));
    if (e.copies >= 2 && !same_as_before(e, size)) {
        changed(e), e.copies = 0;
        return false;
    }
    clear_marks(e, size);
    if (e.copies >= 2) {
        if (!alloc(padded, from, g_upload_kind == kUploadVertex, e.slot)) {
            g_full = true, g_count.full++;
            e.until = g_submits + kFullWait;
            return false;
        }
        e.bound = e.bound_before = frame_recording_serial();
        g_count.made++;
        const Block& b = g_blocks[e.slot.block];
        out = {b.buffer, e.slot.offset, b.ptr + e.slot.offset};
    } else {
        out = upload_alloc(padded, align);
        e.copies++;
    }
    copy_async_hashed(out.ptr, p, size, e.pieces.get());
    if (padded > size) std::memset(out.ptr + size, 0, padded - size);
    return true;
}

void kept_begin_submit() {
    if (g_entries.empty()) return;
    copy_join();  // a submit that was given up may have left some
    g_checked.clear();
    g_submits++, g_count.submits++;
    const uint64_t done = async_gpu() ? frame_completed() : UINT64_MAX;
    std::erase_if(g_retired, [&](const Retired& r) {
        if (r.serial > done) return false;
        give_back(r.slot);
        return true;
    });
    if (g_submits % (g_full ? 16 : 64)) return;
    const uint64_t stale = g_full ? kStaleWhenFull : kStale;
    g_full = false, g_last = nullptr, g_age++;
    std::erase_if(g_entries, [&](auto& it) {
        Entry& e = it.second;
        if (e.asked + stale >= g_submits || g_submits < e.until) return false;
        drop_slot(e);
        return true;
    });
}

void kept_log() {
    if (g_count.submits && (g_count.checked || g_count.made || g_count.full))
        log("nvn: kept uploads per submit: %.2f MB in %.0f copies not made again (%.2f MB of it not checked); %llu new ones, %llu changed and copied "
            "again (%llu of them trusted; %llu waits for the GPU), %llu without room; %zu ranges known, %.1f of %zu MB in use",
            double(g_count.checked_bytes) / 1e6 / double(g_count.submits), double(g_count.checked) / double(g_count.submits),
            double(g_count.trusted_bytes) / 1e6 / double(g_count.submits),
            (unsigned long long)g_count.made, (unsigned long long)g_count.repaired, (unsigned long long)g_count.trusted_wrong, (unsigned long long)g_count.waits,
            (unsigned long long)g_count.full, g_entries.size(), double(g_used) / 1e6,
            size_t(g_blocks.size() * kKeptBlock >> 20));
    g_count = {};
}

}  // namespace nx::nvn::replay
