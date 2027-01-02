// Memory that Android compressed while the app was in the background, brought back at once when it returns. Left alone it comes back
// one page at a time as the game and the replay touch it, each time with a stop in the middle of a frame, for minutes.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nx {

struct PageRun {
    uint64_t from = 0, size = 0;  // bytes
};

// The pages that /proc/self/pagemap's `entries` (the first one of address `from`) say are swapped out, as runs of `most` bytes at most.
void swapped_runs(const uint64_t* entries, size_t count, uint64_t from, uint64_t page, uint64_t most, std::vector<PageRun>& out);

void memory_wake_begin();     // from any thread; on threads of its own. Does nothing while one runs
bool memory_wake_done();      // none runs

}  // namespace nx
