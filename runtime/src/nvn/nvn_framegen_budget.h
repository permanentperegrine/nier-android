// NX_FRAME_GEN: whether the game keeps its own frame rate with it. A made-up picture is worth nothing if the game slows down for
// it (more than a tenth: 54 and 54 look smoother than 60), and going back and forth from frame to frame looks worse than a steady 60: it is left out for whole stretches, of three
// seconds at least, and comes back when the game's own work leaves room for it.
#pragma once

#include <algorithm>
#include <cstdint>

namespace nx::nvn {

class FramegenBudget {
public:
    struct Load {        // in ms, for each of the game's frames; 0: not known
        double gpu = 0;     // the GPU's work for the game itself
        double replay = 0;  // the replay thread's
        double extra = 0;   // the GPU's for the picture in between, shown and all, as last measured
        double calls = 0;   // the replay thread's for it
        bool made = true;   // there is a scene to make one from: not in a menu, a film, while loading
    };
    enum class Why { None, Slow, Room, Trial };

    bool on() const { return on_; }
    // Each of the game's frames, as it is handed to the screen. True: on() changed.
    bool frame(uint64_t now, uint64_t period, const Load& load) {
        const uint64_t took = last_ ? now - last_ : 0;
        last_ = now;
        if (!took || !period) return false;
        if (took > 4 * period) return forget_window(), false;  // loading, a film, a menu: says nothing of the work
        if (on_ && !load.made) return forget_window(), false;  // shows neither that there is room nor that there is none
        took_ += took, frames_++;
        gpu_ = std::max(gpu_, load.gpu), gpu_sum_ += load.gpu, replay_ = std::max(replay_, load.replay);
        longest_[3] = std::max(longest_[3], took);  // the longest three in order, and a place for the next
        for (int k = 3; k > 0 && longest_[k] > longest_[k - 1]; k--) std::swap(longest_[k], longest_[k - 1]);
        longest_[3] = 0;
        return on_ ? while_on(now, period) : while_off(now, period, load);
    }
    Why why() const { return why_; }
    double rate() const { return rate_; }  // the game's, over the time that decided

private:
    static constexpr uint64_t kSecond = 1'000'000'000;
    static constexpr uint64_t kTrial = 12 * kSecond, kWait = 3 * kSecond;
    static constexpr double kMargin = 1.2;  // ms; on the Thor the GPU is full from 15.2 ms in all: 13.1 of the game with 2.1 for this
    static constexpr double kLighter = 0.84;  // there: 13.7 ms after 16.1 failed again, 12.6 after 15.6 held
    bool on_ = true;
    Why why_ = Why::None;
    uint64_t last_ = 0, took_ = 0, frames_ = 0, longest_[4] = {}, since_ = 0, trial_after_ = kTrial, wait_ = kWait;
    double gpu_ = 0, gpu_sum_ = 0, replay_ = 0, rate_ = 0;
    double failed_ = 0;  // the game's GPU work that was too much with it, on average
    double base_ = 0;    // ns: how long the game's frames took without it, where it does not hold its rate anyway; 0: it does
    int strikes_ = 0;

    void forget_window() { std::fill(std::begin(longest_), std::end(longest_), 0), took_ = frames_ = 0, gpu_ = gpu_sum_ = replay_ = 0; }
    // Whether the frames took no more than `percent` of the period, but for the longest `aside` (loading something, a shader).
    double gpu_mean() const { return frames_ ? gpu_sum_ / double(frames_) : 0; }
    bool within(double period, uint64_t percent, int aside) const {
        uint64_t took = took_;
        for (int k = 0; k < aside; k++) took -= longest_[k];
        return double(took) <= double(frames_ - aside) * period * double(percent) / 100;
    }
    bool turn(bool on, uint64_t now, Why why) {
        rate_ = frames_ ? 1e9 * double(frames_) / double(took_) : 0;
        on_ = on, why_ = why, since_ = now, strikes_ = 0;
        forget_window();
        return true;
    }
    // The AYN Thor's 120 Hz screen really has 118, and a game in step with it 58.9 fps: 1.8% below its rate, and in order.
    // Slow: a third of a second in which the game loses more than 10%, its two longest frames aside, three times in a row.
    bool while_on(uint64_t now, uint64_t period) {
        if (!since_) since_ = now;
        if (frames_ < 20) return false;
        const bool slow = !within(std::max(double(period), base_), 110, 2);
        if (within(period, 104, 2)) base_ = 0;
        strikes_ = slow ? strikes_ + 1 : 0;
        if (strikes_ >= 3) {
            // It came back too soon: longer waited for the next time.
            const bool soon = now - since_ < 6 * kSecond;
            wait_ = soon ? std::min(wait_ * 2, 4 * kWait) : kWait;
            trial_after_ = soon ? std::min(trial_after_ * 2, 40 * kSecond) : kTrial;
            failed_ = gpu_mean();
            return turn(false, now, Why::Slow);
        }
        forget_window();
        return false;
    }
    // Room: for two seconds the game was at its rate, there is time for the extra work, and the GPU has clearly less to do than when it
    // was too much: a fight is over. (Until 1.2-test6 two quick pauses in a row asked for 1 to 2 ms more of spare time instead, and a
    // fight on the Thor left it off for 25 s, 20 of them at a steady 59 fps.) The GPU takes longer for the same work when it saves power,
    // so that room may never show: now and then it is tried. Also where the game is slow without it: then it is not to make that
    // a tenth worse.
    bool while_off(uint64_t now, uint64_t period, const Load& load) {
        if (took_ < 2 * kSecond) return false;
        const double ms = double(period) / 1e6;
        const bool steady = within(period, 104, 3);
        const bool known = gpu_ > 0 && load.extra > 0;
        const double gpu = gpu_mean();
        const bool room = known && gpu + load.extra + kMargin <= ms && (!failed_ || gpu <= kLighter * failed_) && replay_ + load.calls + 1.0 <= ms;
        const bool waited = now - since_ >= wait_;
        if (steady && waited && room) return turn(true, now, Why::Room);
        const double each = double(took_) / double(frames_);
        if ((steady || each < 1.3 * double(period)) && now - since_ >= trial_after_) return base_ = steady ? 0 : each, turn(true, now, Why::Trial);
        forget_window();
        return false;
    }
};

}  // namespace nx::nvn
