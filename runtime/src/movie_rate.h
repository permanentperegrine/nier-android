// Whether a film is being shown, from the pictures the game takes out of the decoder (hle_movie.cpp). A film that is only
// made ready also gives it a few, up to minutes before it is shown: so a steady run of them is asked for.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace nx {

class MovieRate {
public:
    // The game took a picture. From one thread at a time.
    void taken(uint64_t now) {
        const uint64_t n = count_.load(std::memory_order_relaxed);
        times_[n % kRun].store(now, std::memory_order_relaxed);
        count_.store(n + 1, std::memory_order_release);
    }

    // From any thread; cheap.
    bool shown(uint64_t now) const {
        const uint64_t n = count_.load(std::memory_order_acquire);
        if (n < kRun) return false;
        const uint64_t last = times_[(n - 1) % kRun].load(std::memory_order_relaxed), first = times_[n % kRun].load(std::memory_order_relaxed);
        return now < last + kGap && last < first + kSpan;
    }

private:
    static constexpr uint64_t kRun = 10;                                        // more than are taken ahead (3 on a device)
    static constexpr uint64_t kSpan = 1'500'000'000ull, kGap = 500'000'000ull;  // ns
    std::array<std::atomic<uint64_t>, kRun> times_{};
    std::atomic<uint64_t> count_{0};
};

bool movie_shown();  // hle_movie.cpp

}  // namespace nx
