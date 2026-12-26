#pragma once
// Index ranges worked out ahead of the replay, on a thread of their own (nvn_index_ahead.cpp).
#include <cstdint>
#include <memory>
#include <vector>

#include "nvn.h"

namespace nx::nvn {

// Between these two (one submit's replay, under the GPU lock) the thread reads the indices of the lists' draws. `end`
// returns once it reads no more guest memory. `trust`: ranges that have stayed the same for long are not worked out in every submit.
void index_ahead_begin(const std::vector<std::shared_ptr<CmdList>>& lists, bool trust = false);
void index_ahead_end();
// The range of `count` indices at `p`, when the thread got there first. `any` false: nothing but restarts.
struct IndexAhead {
    uint32_t lo = 0, hi = 0;
    bool any = false;
};
bool index_ahead_find(const uint8_t* p, uint32_t count, uint32_t index_bytes, IndexAhead& out);
// The replay writes [p, p + size) of guest memory: what the thread read there may be from before.
void index_ahead_wrote(const uint8_t* p, uint64_t size);
void index_ahead_log(uint64_t frames);

}  // namespace nx::nvn
