// nvn_copy_threads.cpp against plain copies: random copies with guest writes between them, as a replay makes them, and
// index_range (nvn_index_range.h) against a plain loop. --bench: what the replay thread spends on a frame's uploads.
//   clang++ -std=c++20 -O2 -pthread -Iruntime/include -Iruntime/src -Iruntime/src/nvn tests/copy_threads_test.cpp
//       runtime/src/nvn/nvn_copy_threads.cpp -o copy_threads_test
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <thread>
#include <vector>

#include "nvn_copy_threads.h"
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
}  // namespace nx

using namespace nx::nvn;

namespace {

// A submit: copies out of `guest` into fresh stretches of `ring`, some guest bytes rewritten in between. Every copy
// must hold the bytes from the moment it was asked for.
bool submits(uint32_t rounds, uint32_t seed) {
    constexpr uint64_t kGuest = 8 << 20, kRing = 48 << 20;
    std::vector<uint8_t> guest(kGuest), ring(kRing), want(kRing);
    std::mt19937 rng(seed);
    for (auto& b : guest) b = uint8_t(rng());
    for (uint32_t r = 0; r < rounds; r++) {
        uint64_t used = 0;
        const uint32_t copies = 1 + rng() % 2500;  // more than the queue holds, at times
        for (uint32_t k = 0; k < copies; k++) {
            const uint64_t size = 1 + (rng() % 50 == 0 ? rng() % (2 << 20) : rng() % 24000);
            if (used + size > kRing) break;
            const uint64_t from = rng() % (kGuest - size);
            std::memcpy(want.data() + used, guest.data() + from, size);
            copy_async(ring.data() + used, guest.data() + from, size);
            used += size;
            if (rng() % 8 == 0) {
                const uint64_t n = 1 + rng() % 512, at = rng() % (kGuest - n);
                copy_before_write(guest.data() + at, n);
                std::memset(guest.data() + at, int(rng()), n);
            }
        }
        copy_join();
        if (std::memcmp(ring.data(), want.data(), used) != 0) {
            std::printf("round %u: the copies differ\n", r);
            return false;
        }
        for (auto& b : guest) b = uint8_t(b * 5 + 1);  // the game goes on once the submit returned
        if (r % 7 == 0) std::this_thread::sleep_for(std::chrono::microseconds(300));  // the helpers fall asleep
    }
    return true;
}

// copy_async_kept: all three hold the same bytes even while another thread writes the source, and copy_same.
bool kept(uint32_t rounds) {
    std::mt19937 rng(9);
    constexpr uint64_t kMost = 3 << 20;
    std::vector<uint8_t> src(kMost), dst(kMost), mid(kMost), also(kMost), other(kMost);
    for (uint32_t r = 0; r < rounds; r++) {
        const uint64_t n = 1 + rng() % (r % 3 ? 9000 : kMost - 1);
        for (uint64_t k = 0; k < n; k += 1 + rng() % 64) src[k] = uint8_t(rng());
        copy_async_kept(dst.data(), mid.data(), r % 2 ? also.data() : nullptr, src.data(), n);
        for (uint32_t k = 0; k < 40; k++) copy_async(other.data() + k * 8192, src.data(), 8192);  // others in the queue
        const uint64_t at = rng() % n;
        if (r % 4 == 0) {
            copy_before_write(src.data() + at, 1);
            const uint8_t old = src[at]++;
            if (mid[at] != old || dst[at] != old) return std::printf("round %u: written before it was kept\n", r), false;
            src[at] = old;
        }
        copy_join();
        if (std::memcmp(dst.data(), src.data(), n) || std::memcmp(mid.data(), src.data(), n) ||
            (r % 2 && std::memcmp(also.data(), src.data(), n)))
            return std::printf("round %u: a kept copy differs\n", r), false;
        if (!copy_same(src.data(), mid.data(), n)) return std::printf("round %u: said to differ\n", r), false;
        mid[at]++;
        if (copy_same(src.data(), mid.data(), n)) return std::printf("round %u: said to be the same\n", r), false;
        copy_async(other.data(), src.data(), 8192);  // a compare between copies leaves them to the join
        if (!copy_same(src.data(), dst.data(), n)) return std::printf("round %u: said to differ, 2\n", r), false;
        copy_join();
    }
    return true;
}

template <class T>
bool ranges(uint32_t seed) {
    std::mt19937 rng(seed);
    for (uint32_t r = 0; r < 4000; r++) {
        std::vector<T> v(rng() % 200);
        for (T& i : v) i = rng() % 6 == 0 || r % 50 == 0 ? T(~T(0)) : T(rng() % (r % 3 ? 5000 : 0xFFFFFFFFu));
        uint32_t lo = UINT32_MAX, hi = 0;
        bool any = false;
        for (T i : v)
            if (i != T(~T(0))) any = true, lo = std::min(lo, uint32_t(i)), hi = std::max(hi, uint32_t(i));
        uint32_t a = 0, b = 0;
        const bool found = index_range(reinterpret_cast<const uint8_t*>(v.data()), uint32_t(v.size()), sizeof(T), a, b);
        if (found != any || (any && (a != lo || b != hi))) {
            std::printf("index range of %zu-byte indices differs in round %u\n", sizeof(T), r);
            return false;
        }
    }
    return true;
}

void bench() {
    constexpr uint64_t kGuest = 256 << 20, kFrame = 70 << 20, kCopy = 50000;
    std::vector<uint8_t> guest(kGuest, 1), ring(kFrame + kCopy, 2);
    for (int async = 0; async < 2; async++) {
        uint64_t ns = 0;
        for (int frame = 0; frame < 30; frame++) {
            const uint64_t t0 = nx::plat::monotonic_ns();
            for (uint64_t at = 0; at + kCopy <= kFrame; at += kCopy) {
                const uint8_t* from = guest.data() + (at * 3 + uint64_t(frame) * 7919) % (kGuest - kCopy);
                if (async) copy_async(ring.data() + at, from, kCopy);
                else std::memcpy(ring.data() + at, from, kCopy);
                for (volatile int w = 0; w < 2000; w = w + 1) {  // the draw's recording
                }
            }
            copy_join();
            ns += nx::plat::monotonic_ns() - t0;
        }
        std::printf("%s: %.2f ms per frame\n", async ? "helpers" : "one thread", double(ns) / 30e6);
    }
    copy_log(30);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && !std::strcmp(argv[1], "--bench")) return bench(), 0;
    const uint32_t rounds = argc > 1 ? uint32_t(std::atoi(argv[1])) : 60;
    if (!submits(rounds, 1) || !submits(rounds, 2) || !kept(rounds * 5)) return 1;
    if (!ranges<uint8_t>(3) || !ranges<uint16_t>(4) || !ranges<uint32_t>(5)) return 1;
    copy_log(2 * rounds);
    std::printf("ok\n");
    return 0;
}
