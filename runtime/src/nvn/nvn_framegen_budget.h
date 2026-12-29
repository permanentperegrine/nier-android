// NX_FRAME_GEN: whether the game keeps its own frame rate with it. A made-up picture is worth nothing if the game slows down for
// it, and going back and forth from frame to frame looks worse than a steady 60: it is left out for whole stretches, of three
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
    };
    enum class Why { None, Slow, Room, Trial };

    bool on() const { return on_; }
    // Each of the game's frames, as it is handed to the screen. True: on() changed.
    bool frame(uint64_t now, uint64_t period, const Load& load) {
        const uint64_t took = last_ ? now - last_ : 0;
        last_ = now;
        if (!took || !period) return false;
        if (took > 4 * period) return forget_window(), false;  // loading, a film, a menu: says nothing of the work
        took_ += took, frames_++;
        gpu_ = std::max(gpu_, load.gpu), replay_ = std::max(replay_, load.replay);
        longest_ = std::max(longest_, took);
        return on_ ? while_on(now, period) : while_off(now, period, load);
    }
    Why why() const { return why_; }
    double rate() const { return rate_; }  // the game's, over the time that decided

private:
    static constexpr uint64_t kSecond = 1'000'000'000;
    bool on_ = true;
    Why why_ = Why::None;
    uint64_t last_ = 0, took_ = 0, frames_ = 0, longest_ = 0, since_ = 0, trial_after_ = 15 * kSecond;
    double gpu_ = 0, replay_ = 0, rate_ = 0, margin_ = 1.5;
    int strikes_ = 0;

    void forget_window() { took_ = frames_ = longest_ = 0, gpu_ = replay_ = 0; }
    bool turn(bool on, uint64_t now, Why why) {
        rate_ = frames_ ? 1e9 * double(frames_) / double(took_) : 0;
        on_ = on, why_ = why, since_ = now, strikes_ = 0;
        forget_window();
        return true;
    }
    // Slow: a third of a second in which the game loses more than 4%, its longest frame aside, twice in a row.
    bool while_on(uint64_t now, uint64_t period) {
        if (!since_) since_ = now;
        if (frames_ < 20) return false;
        const bool slow = took_ - longest_ > (frames_ - 1) * period * 104 / 100;
        strikes_ = slow ? strikes_ + 1 : 0;
        if (strikes_ >= 2) {
            // It came back too soon: more room is asked for the next time, and longer waited for a trial.
            const bool soon = now - since_ < 6 * kSecond;
            if (soon && why_ == Why::Room) margin_ = std::min(margin_ + 1.0, 4.0);
            else if (!soon) margin_ = std::max(margin_ - 0.5, 1.5);
            trial_after_ = soon ? std::min(trial_after_ * 2, 120 * kSecond) : 15 * kSecond;
            return turn(false, now, Why::Slow);
        }
        forget_window();
        return false;
    }
    // Room: for two seconds the game was at its rate and its heaviest frames had room for the extra work. The GPU takes longer
    // for the same work when it saves power, so that room may never show: now and then it is tried.
    bool while_off(uint64_t now, uint64_t period, const Load& load) {
        if (took_ < 2 * kSecond) return false;
        const double ms = double(period) / 1e6;
        const bool steady = took_ - longest_ <= (frames_ - 1) * period * 102 / 100;
        const bool known = gpu_ > 0 && load.extra > 0;
        const bool room = known && gpu_ + load.extra + margin_ <= ms && replay_ + load.calls + 1.0 <= ms;
        const bool waited = now - since_ >= 3 * kSecond;
        if (steady && waited && room) return turn(true, now, Why::Room);
        if (steady && now - since_ >= trial_after_) return turn(true, now, Why::Trial);
        forget_window();
        return false;
    }
};

}  // namespace nx::nvn
