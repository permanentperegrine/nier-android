// What an engine that sizes its 3D resolution from the GPU's time is told (nvn_gpu_busy.cpp). NieR's rule, once a frame (main+9bf3e0):
// over 45 ms twice: 7% down; over 32, or if the last two times go on like that: 1% down; under 30: 1% up.
#pragma once

#include <algorithm>

namespace nx::nvn {

// A GPU timestamp is a tick of the Switch's 614.4 MHz clock: 625/384 ns. NieR reckons with that itself and never asks NVN.
constexpr unsigned long long ns_to_ticks(unsigned long long ns) { return ns / 625 * 384 + ns % 625 * 384 / 625; }
constexpr unsigned long long ticks_to_ns(unsigned long long ticks) { return ticks / 384 * 625 + ticks % 384 * 625 / 384; }

// Without NX_HOLD_FPS. Until 1.2 the timestamps were nanoseconds, so the engine took every time for 1.63 times as long and went down
// at 19.7 ms. That is kept there: its own 32 would be half of 60 fps.
constexpr double kStretchOff = 625.0 / 384.0;

// Left free beside a made-up picture (NX_FRAME_GEN), in ms. On the Thor the GPU was full at 15.2 ms for both together: the replay waited and the
// game lost frames (log of 2 January). With 2 the resolution stays where it is up to 14.4, and climbs up to 12.5.
constexpr double kMadeMargin = 2;

// What the GPU's time is multiplied by with NX_HOLD_FPS, from the averages in ms: 32 (where it goes down) over what the GPU may
// take. That is a frame of the wanted rate, less what a frame takes beside the replayed submit and less `reserve` (a made-up
// picture's share, NX_FRAME_GEN), but:
// - as long as the replay when that takes longer: fewer pixels do not shorten such a frame. In build 44 the scale went to its
//   floor in those places and the frame rate stayed (the GPU's clock drops with its load, so its time did as well);
// - what it takes now while the rate is held: neither lower nor higher. Held: up to 3% below it, as the AYN Thor's 120 Hz screen has 118
//   and the game in step with it 58.9 fps.
inline double stretch_for(double gpu, double replay, double frame, double wanted, double reserve = 0) {
    constexpr double kLowersAt = 32.0, kBeside = 1.2, kHeld = 31.0;
    double may = std::max(std::max(wanted - kBeside, replay + 0.5) - reserve, 1.0);
    if (frame < wanted * 1.03 && gpu < wanted - 0.3 - reserve) may = std::max(may, gpu * kLowersAt / kHeld);
    return std::max(0.5, kLowersAt / may);
}

// Every frame is told to take twice what makes the engine go down, whatever the GPU took.
inline double stretch_to_floor(double gpu) { return std::clamp(64.0 / std::max(gpu, 0.1), 1.0, 20.0); }

// With a floor of 100% (NX_NIER_MIN_SCALE=1): the full resolution all the time. NieR takes a floor only below its own 83%, so it is told
// this for every frame, whatever the GPU took, and climbs to 100% and stays.
constexpr int kFullScale = 10000;
constexpr double kFullTold = 8.0;

// The ms that the engine is told, once for each replayed frame. To climb, the heaviest moments of the last second or two must leave
// room as well: running through the city ruins, the GPU takes 3 ms longer for 12 frames about every second (NX_SKIP_HIDDEN), and a
// resolution that fits only between those costs frames in each.
class HoldRate {
public:
    double told(double gpu, double replay, double frame, double wanted, double reserve = 0) {
        constexpr double kHeld = 31.0, kFades = 0.01;
        peak_ = std::max(gpu, peak_ + kFades * (gpu - peak_));
        const double stretch = stretch_for(gpu, replay, frame, wanted, reserve), now = gpu * stretch;
        return now >= kHeld ? now : std::min(kHeld, peak_ * stretch);
    }

private:
    double peak_ = 0;
};

}  // namespace nx::nvn
