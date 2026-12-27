// nvn_index_ahead.cpp: a thread that reads a submit's indices while the replay asks for them and writes some of them.
// Every answer must be what the replay would have read at that moment.
//   g++ -std=c++20 -O1 -g -pthread -Iruntime/include -Iruntime/src -Iruntime/src/nvn -I<Vulkan headers>
//       tests/index_ahead_test.cpp runtime/src/nvn/nvn_index_ahead.cpp -o index_ahead_test
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <random>
#include <thread>

#include "nvn_index_ahead.h"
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
void place_middle_cores() {}
uint64_t monotonic_ns() {
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
}
}  // namespace plat
namespace nvn {
static MemoryPool g_pool;
static std::shared_ptr<CmdList> g_called;
uint32_t index_size(uint32_t type) { return type == 0 ? 1 : type == 1 ? 2 : 4; }
MemoryPool* pool_at_gpu(uint64_t gpu, uint64_t* offset) {
    if (gpu < g_pool.gpu) return nullptr;
    *offset = gpu - g_pool.gpu;
    return *offset < g_pool.size ? &g_pool : nullptr;
}
std::shared_ptr<CmdList> command_list(uint64_t handle) { return handle == 1 ? g_called : nullptr; }
}  // namespace nvn
}  // namespace nx

using namespace nx::nvn;

int main() {
    std::mt19937 rng(11);
    std::vector<uint8_t> memory(8 << 20);
    for (auto& b : memory) b = uint8_t(rng());
    g_pool.memory = uint64_t(uintptr_t(memory.data())), g_pool.size = memory.size(), g_pool.gpu = 0x100000000ull;
    uint64_t found = 0, asked = 0;
    for (int submit = 0; submit < 400; submit++) {
        auto list = [&](int draws) {
            auto l = std::make_shared<CmdList>();
            for (int k = 0; k < draws; k++) {
                Cmd c{};
                c.op = Cmd::DrawElements, c.mask = rng() % 3;
                c.i[0] = int32_t(rng() % 20 ? 3 + rng() % 6000 : 0);
                c.a[0] = g_pool.gpu + rng() % 300 * 16384 + rng() % 2 * 64;
                if (rng() % 100 == 0) c.a[0] = g_pool.gpu + g_pool.size - 8, c.i[0] = 1 << 30;  // skipped by the replay
                l->cmds.push_back(c);
            }
            return l;
        };
        g_called = list(100);
        std::vector<std::shared_ptr<CmdList>> lists{list(300), list(submit % 50 == 0 ? 6000 : 300)};
        Cmd call{};
        call.op = Cmd::CallList, call.a[0] = 1 + rng() % 2;  // 2: a handle that is not known
        lists[0]->cmds.push_back(call);
        index_ahead_begin(lists);
        if (submit % 2) std::this_thread::sleep_for(std::chrono::microseconds(rng() % 2000));  // the thread wakes up
        for (const auto& l : lists)
            for (const Cmd& c : l->cmds) {
                if (c.op != Cmd::DrawElements || c.i[0] <= 0 || c.i[0] == 1 << 30) continue;
                uint8_t* p = memory.data() + (c.a[0] - g_pool.gpu);
                if (rng() % 16 == 0) {
                    uint8_t* at = memory.data() + rng() % 300 * 16384;
                    // Now and then a large one, which is kept as a range.
                    const size_t size = rng() % 6 ? 256 : std::min<size_t>(size_t(rng() % 100 + 60) * 4096, size_t(memory.data() + memory.size() - at));
                    index_ahead_wrote(at, size);
                    std::memset(at, int(rng()), size);
                }
                if (rng() % 8 == 0) for (volatile int w = 0; w < 3000; w = w + 1) {
                    }
                const uint32_t bytes = index_size(c.mask), count = uint32_t(c.i[0]);
                IndexAhead a, now;
                asked++;
                if (!index_ahead_find(p, count, bytes, a)) continue;
                found++;
                now.any = index_range(p, count, bytes, now.lo, now.hi);
                if (a.any != now.any || (a.any && (a.lo != now.lo || a.hi != now.hi)))
                    return std::printf("submit %d: an old range\n", submit), 1;
            }
        index_ahead_end();
        for (int k = 0; k < 2000; k++) memory[rng() % memory.size()] = uint8_t(rng());  // the game goes on
    }
    index_ahead_log(400);
    // `trust`: the same draws for long are not read in every submit, and a change is seen within four.
    auto still = std::make_shared<CmdList>();
    for (int k = 0; k < 200; k++) {
        Cmd c{};
        c.op = Cmd::DrawElements, c.mask = 1, c.i[0] = 3000, c.a[0] = g_pool.gpu + uint64_t(k) * 16384;
        still->cmds.push_back(c);
    }
    int old = 0;
    for (int submit = 0; submit < 600; submit++) {
        // Every index another. In one of these the first draw may be due, and then all are read at once.
        const int since = submit < 150 ? 1000 : (submit - 150) % 201;
        if (since == 0)
            for (size_t at = 0; at + 2 <= 200 * 16384; at += 2) memory[at] = uint8_t(submit), memory[at + 1] = 0;
        index_ahead_begin({still}, true);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        for (const Cmd& c : still->cmds) {
            const uint8_t* p = memory.data() + (c.a[0] - g_pool.gpu);
            IndexAhead a, now;
            if (!index_ahead_find(p, 3000, 2, a)) continue;
            now.any = index_range(p, 3000, 2, now.lo, now.hi);
            const bool right = a.any == now.any && a.lo == now.lo && a.hi == now.hi;
            old += !right;
            if (!right && since > 3) return std::printf("submit %d: an old range, trusted\n", submit), 1;
        }
        index_ahead_end();
    }
    if (!old) return std::printf("nothing was trusted\n"), 1;
    index_ahead_log(600);
    std::printf("%llu of %llu found\n", (unsigned long long)found, (unsigned long long)asked);
    return found ? 0 : 1;
}
