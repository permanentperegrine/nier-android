#pragma once
// Which of the performance test's settings was on when (nvn_perf_test.cpp): what the player marks in the log
// (games/nier/live.cpp) was seen some seconds before, and the test may have gone on to another one since.
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace nx::nvn {

class SettingHistory {
public:
    struct Span {
        int setting;
        uint64_t from, to;  // ns; the last one's `to` is the end of what was asked for
    };

    // With every frame: only changes are kept.
    void note(int setting, uint64_t now) {
        std::lock_guard lk(lock_);
        if (!changes_.empty() && changes_.back().setting == setting) return;
        changes_.push_back({setting, now});
        if (changes_.size() > kKept) changes_.pop_front();
    }

    // The settings between two times, oldest first.
    std::vector<Span> between(uint64_t from, uint64_t to) const {
        std::lock_guard lk(lock_);
        std::vector<Span> out;
        for (size_t k = 0; k < changes_.size(); k++) {
            const uint64_t begin = changes_[k].at > from ? changes_[k].at : from;
            const uint64_t next = k + 1 < changes_.size() ? changes_[k + 1].at : to;
            const uint64_t end = next < to ? next : to;
            if (begin < end) out.push_back({changes_[k].setting, begin, end});
        }
        return out;
    }

    // Another test, whose settings have the same numbers.
    void clear() {
        std::lock_guard lk(lock_);
        changes_.clear();
    }

private:
    static constexpr size_t kKept = 32;
    struct Change {
        int setting;
        uint64_t at;
    };
    mutable std::mutex lock_;
    std::deque<Change> changes_;
};

}  // namespace nx::nvn
