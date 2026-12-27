// Where one thread sleeps until another posts, once per sleep (kernel.cpp). A condition variable needs a mutex of its own on
// both sides and wakes its thread into the lock the other still holds; this is one word and at most one system call each.
#pragma once

#include <atomic>
#include <cstdint>

#if defined(__linux__)
#include <cerrno>
#include <ctime>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <unistd.h>
#else
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <utility>
#endif

namespace nx {

#if defined(__linux__)
class Parking {
public:
    // Any thread. The sleeper may be gone as soon as the word is written: the system call then finds nobody.
    void post() {
        if (word_.exchange(kPosted, std::memory_order_acq_rel) == kAsleep) call(FUTEX_WAKE_PRIVATE, 1, nullptr);
    }
    // The one thread that sleeps here. False: `ns` went by (< 0: no limit) without a post.
    bool wait(int64_t ns) {
        timespec until{};
        if (ns >= 0) {
            clock_gettime(CLOCK_MONOTONIC, &until);
            if (ns / 1'000'000'000 > kLongest) ns = -1;
            else {
                until.tv_sec += time_t(ns / 1'000'000'000), until.tv_nsec += long(ns % 1'000'000'000);
                if (until.tv_nsec >= 1'000'000'000) until.tv_sec++, until.tv_nsec -= 1'000'000'000;
            }
        }
        uint32_t was = kNothing;
        if (!word_.compare_exchange_strong(was, kAsleep, std::memory_order_acq_rel)) return take();
        for (;;) {
            // FUTEX_WAIT_BITSET takes a point in time, of CLOCK_MONOTONIC.
            const long r = call(FUTEX_WAIT_BITSET_PRIVATE, kAsleep, ns >= 0 ? &until : nullptr);
            if (word_.load(std::memory_order_acquire) == kPosted) return take();
            if (r == -1 && errno == ETIMEDOUT) {
                was = kAsleep;
                return !word_.compare_exchange_strong(was, kNothing, std::memory_order_acq_rel) && take();
            }
        }
    }

private:
    static constexpr uint32_t kNothing = 0, kPosted = 1, kAsleep = 2;
    static constexpr int64_t kLongest = 1'000'000'000;  // seconds
    std::atomic<uint32_t> word_{kNothing};
    bool take() {
        word_.store(kNothing, std::memory_order_release);
        return true;
    }
    long call(int op, uint32_t value, const timespec* until) {
        return syscall(SYS_futex, reinterpret_cast<uint32_t*>(&word_), op, value, until, nullptr, FUTEX_BITSET_MATCH_ANY);
    }
};
#else
class Parking {
public:
    void post() {
        std::lock_guard lk(lock_);
        posted_ = true;
        cv_.notify_one();
    }
    bool wait(int64_t ns) {
        std::unique_lock lk(lock_);
        if (ns < 0) cv_.wait(lk, [&] { return posted_; });
        else cv_.wait_for(lk, std::chrono::nanoseconds(ns), [&] { return posted_; });
        return std::exchange(posted_, false);
    }

private:
    std::mutex lock_;
    std::condition_variable cv_;
    bool posted_ = false;
};
#endif

}  // namespace nx
