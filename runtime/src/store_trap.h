// Who stores into a small block of the game's memory: for a short time its page is read-only, and each store into it is
// noted with the registers and the call stack before it goes on (store_trap.cpp). For finding the game's own function
// behind something seen in memory (games/nier/live.cpp). Android on 64-bit ARM only; elsewhere begin() fails.
#pragma once

#include <cstdint>
#include <vector>

namespace nx::plat {

struct StoreHit {
    uint64_t address = 0, pc = 0, sp = 0;
    uint64_t x[31] = {};
    uint64_t callers[16] = {};  // return addresses, innermost first; 0 ends them
};

// [from, to) must lie in one page of plain read/write memory. While it is trapped a system call that writes into that
// page fails, so keep it short.
bool store_trap_begin(uint64_t from, uint64_t to);
void store_trap_rearm();  // the page is open after a store: call it often
std::vector<StoreHit> store_trap_end();
size_t store_trap_hits();

// From the signal handler: true when the fault was the trap's and the store can go on.
bool store_trap_fault(void* at, void* context);

}  // namespace nx::plat
