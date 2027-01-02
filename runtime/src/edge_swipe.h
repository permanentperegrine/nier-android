// A finger that comes in from the right or the top edge of the screen (platform_android_input.cpp): a swipe, which opens
// the settings or the menu in the activities that have them, or a touch as any other, which the game gets a moment later.
#pragma once

#include <cmath>
#include <cstdint>

namespace nx::plat {

class EdgeSwipe {
public:
    enum Edge { kRight, kTop };
    enum Result { kNotOurs, kWaiting, kSwipe, kOrdinary };  // kOrdinary: once, then it is not ours any more

    explicit EdgeSwipe(Edge edge = kRight) : edge_(edge) {}
    // x, y in pixels of a screen of w by h. Whether the finger is kept from the game for now.
    bool down(int32_t id, float x, float y, float w, float h, uint64_t now) {
        if (id_ >= 0 || (edge_ == kTop ? y > kStrip * h : x < w - kStrip * h)) return false;
        id_ = id, x0_ = x, y0_ = y, h_ = h, since_ = now, done_ = false;
        return true;
    }
    Result move(int32_t id, float x, float y, uint64_t now) {
        if (id < 0 || id != id_) return kNotOurs;
        if (done_) return kWaiting;  // the rest of a swipe
        const bool top = edge_ == kTop;
        const float in = (top ? y - y0_ : x0_ - x) / h_, along = std::abs(top ? x - x0_ : y - y0_) / h_;
        if (in >= kFar && in > 1.5f * along) {
            done_ = true;
            return kSwipe;
        }
        if (along < kAside && now - since_ < kTimeNs) return kWaiting;
        id_ = -1;
        return kOrdinary;
    }
    void up(int32_t id) { if (id == id_) id_ = -1; }
    void clear() { id_ = -1; }

private:
    // Fractions of the height: the strip is some 2 mm wide on a phone, without a button of the usual layout.
    static constexpr float kStrip = 0.05f, kFar = 0.10f, kAside = 0.08f;
    static constexpr uint64_t kTimeNs = 400'000'000;
    Edge edge_;
    int32_t id_ = -1;
    float x0_ = 0, y0_ = 0, h_ = 1;
    uint64_t since_ = 0;
    bool done_ = false;
};

}  // namespace nx::plat
