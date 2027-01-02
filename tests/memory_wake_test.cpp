// Which pages are brought back after the app was in the background (memory_wake.h), and that memory reads the same afterwards.
//   g++ -std=c++20 -pthread -Iruntime/include -Iruntime/src tests/memory_wake_test.cpp runtime/src/memory_wake.cpp
#include <chrono>
#include <cstdio>
#include <sys/mman.h>
#include <thread>

#include "memory_wake.h"

namespace nx {
int g_told = 0;
void log(const char*, ...) { g_told++; }
namespace plat {
uint64_t monotonic_ns() { return uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()); }
}  // namespace plat
}  // namespace nx

int failed = 0;
void check(bool ok, const char* what) {
    if (!ok) failed++;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
}

int main() {
    constexpr uint64_t S = 1ull << 62, P = 1ull << 63, page = 4096;
    std::vector<nx::PageRun> r;
    const uint64_t a[] = {P, S, S, 0, S, P, S, S, S, S};
    nx::swapped_runs(a, 10, 0x10000, page, 3 * page, r);
    check(r.size() == 4, "runs: two, one, and four as three and one");
    check(r.size() == 4 && r[0].from == 0x11000 && r[0].size == 2 * page && r[1].from == 0x14000 && r[1].size == page &&
              r[2].from == 0x16000 && r[2].size == 3 * page && r[3].from == 0x19000 && r[3].size == page, "their places and sizes");
    const uint64_t b[] = {S};
    nx::swapped_runs(b, 1, 0x1a000, page, 3 * page, r);
    check(r.size() == 5 && r[3].size == page, "another call begins a run of its own");

    // Real memory, one part of it write-protected and one closed. Pages are only swapped out where the machine has swap.
    const size_t size = 64u << 20;
    auto* m = static_cast<uint8_t*>(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    for (size_t k = 0; k < size; k += 64) m[k] = uint8_t(k >> 6);
    mprotect(m + (16u << 20), 16u << 20, PROT_READ);
    mprotect(m + (32u << 20), 16u << 20, PROT_NONE);
    madvise(m, size, 21 /* MADV_PAGEOUT */);
    nx::memory_wake_begin();
    nx::memory_wake_begin();  // while one runs: nothing
    while (!nx::memory_wake_done()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    check(nx::g_told == 1, "one run, told once");
    mprotect(m + (32u << 20), 16u << 20, PROT_READ);
    bool same = true;
    for (size_t k = 0; k < size; k += 64) same &= m[k] == uint8_t(k >> 6);
    check(same, "memory is as it was");
    std::printf("%d failed\n", failed);
    return failed != 0;
}
