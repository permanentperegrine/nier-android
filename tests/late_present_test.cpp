// The second picture of a frame, handed to the screen by a thread of its own (nvn_late_present.h):
//   g++ -std=c++20 -pthread -Iruntime/src/nvn tests/late_present_test.cpp
#include <atomic>
#include <chrono>
#include <cstdio>

#include "nvn_late_present.h"

using namespace std::chrono_literals;

int main() {
    auto& late = *new nx::nvn::LatePresent;
    std::mutex queue;
    int shown = 0, wrong = 0;  // no atomics: join() has to be enough
    std::atomic<bool> waiting = false;
    std::chrono::nanoseconds held{}, queue_held{};
    for (int k = 0; k < 50; k++) {
        late.join();
        wrong += shown != k;
        const auto t0 = std::chrono::steady_clock::now();
        late.hand_over([&] { waiting = true, std::this_thread::sleep_for(8ms), waiting = false; },
                       [&] { wrong += waiting || queue.try_lock(); shown++; }, queue);
        held += std::chrono::steady_clock::now() - t0;
        const auto t1 = std::chrono::steady_clock::now();  // the next frame's work is queued meanwhile
        { std::lock_guard lk(queue); }
        queue_held += std::chrono::steady_clock::now() - t1;
    }
    late.join();
    const double ms = double(held.count()) / 50e6, queue_ms = double(queue_held.count()) / 50e6;
    std::printf("%d shown, %d wrong; %.3f ms held up for each, %.3f ms for the queue\n", shown, wrong, ms, queue_ms);
    return shown != 50 || wrong || ms > 2 || queue_ms > 2;
}
