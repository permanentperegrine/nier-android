#pragma once
// Upload copies shared out to helper threads (nvn_copy_threads.cpp).
#include <cstdint>

namespace nx::nvn {

// `size` bytes from `src` (guest memory) to `dst` (upload memory), now or on a helper thread. Until copy_join returns,
// neither the source may change nor the destination be read or handed to the GPU. One thread at a time queues and joins
// (the replay's, under the GPU lock).
void copy_async(uint8_t* dst, const uint8_t* src, uint64_t size);
void copy_join();  // every copy queued so far is done; takes part in what is left
// Before [p, p + size) of guest memory is written: joins when a queued copy may still read it.
void copy_before_write(const uint8_t* p, uint64_t size);
void copy_log(uint64_t frames);  // per frame: what the helpers took over and what waiting for them cost
uint32_t copy_threads();         // helpers in use (NX_COPY_THREADS); 0: every copy is made where it is asked for

}  // namespace nx::nvn
