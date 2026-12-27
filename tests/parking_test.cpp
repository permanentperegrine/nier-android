// Parking (runtime/src/parking.h): every post ends one sleep, no matter which comes first, and a sleep ends in time.
#include "parking.h"

#include <chrono>
#include <cstdio>
#include <thread>

int main() {
    int failures = 0;
    const auto now = [] { return std::chrono::steady_clock::now(); };
    nx::Parking here, there;
    // Back and forth: a lost post hangs, a post kept too long breaks the order.
    constexpr int kRounds = 60000;
    int ball = 0;
    std::thread other([&] {
        for (int k = 0; k < kRounds; k++) {
            there.wait(-1);
            if (ball != 2 * k + 1) failures++;
            ball++;
            here.post();
        }
    });
    for (int k = 0; k < kRounds; k++) {
        ball++;
        there.post();
        // Now and then with a limit it often just misses: what kernel.cpp's block does then.
        if (k % 3 || !here.wait(k % 2000)) here.wait(-1);
        if (ball != 2 * k + 2) failures++;
    }
    other.join();
    if (here.wait(0)) failures++;  // nothing is left over
    const auto t0 = now();
    if (here.wait(20'000'000)) failures++;
    if (now() - t0 < std::chrono::milliseconds(19)) failures++;
    here.post();
    if (!here.wait(0) || here.wait(0)) failures++;
    if (failures) return std::printf("parking: %d failures\n", failures), 1;
    std::printf("parking: ok\n");
}
