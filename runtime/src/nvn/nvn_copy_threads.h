#pragma once
// Upload copies shared out to helper threads (nvn_copy_threads.cpp).
#include <cstdint>

namespace nx::nvn {

// `size` bytes from `src` (guest memory) to `dst` (upload memory), now or on a helper thread. Until copy_join returns,
// neither the source may change nor the destination be read or handed to the GPU. One thread at a time queues and joins
// (the replay's, under the GPU lock).
void copy_async(uint8_t* dst, const uint8_t* src, uint64_t size);
// The same by way of `mid`, which keeps the bytes as they were read; `dst` (and `also`, unless null) get them from there,
// so that all hold the same bytes even when the source changes meanwhile. None may be used before copy_join.
void copy_async_kept(uint8_t* dst, uint8_t* mid, uint8_t* also, const uint8_t* src, uint64_t size);
// Whether the two hold the same bytes, now: big ones are compared by the helpers and this thread together.
bool copy_same(const uint8_t* a, const uint8_t* b, uint64_t size);
// Copies and checks in pieces, each with a hash of the bytes read (nvn_kept_uploads.cpp). `pieces` holds copy_pieces(size)
// of them and belongs to the helpers until copy_join.
struct PieceHash {
    uint64_t hash = 0;
    bool differs = false;  // set when the bytes were not those of the hash before
};
uint32_t copy_pieces(uint64_t size);
void copy_async_hashed(uint8_t* dst, const uint8_t* src, uint64_t size, PieceHash* pieces);  // copy_async, with new hashes
void copy_check(const uint8_t* src, uint64_t size, PieceHash* pieces);  // only read: marks the pieces that differ
void copy_on_difference(void (*repair)());  // called by copy_join, on its thread, when a check marked any
void copy_differing(uint8_t* dst, const uint8_t* src, uint64_t size, PieceHash* pieces);  // the marked ones, now
void copy_join();  // every copy queued so far is done; takes part in what is left
// Before [p, p + size) of guest memory is written: joins when a queued copy may still read it.
void copy_before_write(const uint8_t* p, uint64_t size);
void copy_log(uint64_t frames);  // per frame: what the helpers took over and what waiting for them cost
void copy_lazy(bool on);         // helpers woken less often and asleep sooner (NX_LAZY_COPIES)
uint32_t copy_threads();         // helpers in use (NX_COPY_THREADS); 0: every copy is made where it is asked for

}  // namespace nx::nvn
