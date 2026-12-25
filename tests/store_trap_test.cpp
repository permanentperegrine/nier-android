// runtime/src/store_trap.cpp, on 64-bit ARM Android (a static build also runs under qemu-aarch64):
//   aarch64-linux-android29-clang++ -std=c++20 -O2 -fno-omit-frame-pointer -static -Iruntime/src tests/store_trap_test.cpp runtime/src/store_trap.cpp
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <cstdio>
#include <thread>

#include "store_trap.h"

using namespace nx::plat;

static void handler(int, siginfo_t* info, void* context) {
    if (!store_trap_fault(info->si_addr, context)) _exit(3);
}
__attribute__((noinline)) static void store(volatile uint32_t* p, uint32_t v) { *p = v; }
__attribute__((noinline)) static void use_item(volatile uint32_t* p, uint32_t v) {
    store(p, v);
    asm volatile("");
}

int main() {
    struct sigaction sa{};
    sa.sa_sigaction = handler, sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, nullptr);
    auto* m = static_cast<uint32_t*>(mmap(nullptr, 8192, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0));
    const uint64_t from = reinterpret_cast<uint64_t>(m) + 400;
    int failed = 0;
    auto check = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what), failed += !ok; };
    check(!store_trap_begin(from, from + 8192), "not over a page's end");
    check(store_trap_begin(from, from + 40), "begins");
    use_item(m + 1, 7);  // the same page, not trapped
    store_trap_rearm();
    use_item(m + 102, 5);
    check(m[1] == 7 && m[102] == 5, "the stores happen");
    auto hits = store_trap_end();
    check(hits.size() == 1 && hits[0].address == from + 8 && hits[0].x[1] == 5 && hits[0].callers[0], "one hit, with registers and callers");
    use_item(m + 101, 6);
    check(m[101] == 6 && store_trap_hits() == 1, "nothing after the end");
    // Stores from two threads while it is armed again and again.
    store_trap_begin(from, from + 40);
    std::atomic<bool> stop{false};
    uint32_t n[2] = {};
    std::thread a([&] { while (!stop) store(m + 100, ++n[0]); }), b([&] { while (!stop) store(m + 900, ++n[1]); });
    for (int k = 0; k < 300; k++) store_trap_rearm(), usleep(300);
    hits = store_trap_end();
    stop = true, a.join(), b.join();
    check(hits.size() == 32 && m[100] == n[0] && m[900] == n[1], "no store is lost");
    return failed != 0;
}
