// Where an object is on the screen, for "Skip hidden objects" (nvn_skip_hidden.cpp): whether all of it is outside the view, and
// whether part of it has come in over the screen's edge since it was last tested. Only what a test can have seen counts as
// hidden. Matrices are rows, and points columns, as in NieR's vertex shaders.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nx::nvn {

struct Bounds {  // of a mesh, in its own space
    float lo[3] = {}, hi[3] = {};
};

struct Seen {
    bool known = false;
    bool outside = false;  // every copy is beyond one of the view's sides, with some room
    bool behind = false;   // part of it is behind the eye, so it has no edges on the screen
    float edge[4] = {};    // left, right, bottom, top; the screen is -1 to 1
    float size = 0;        // of the largest copy without the room, of the screen's height; 0: not known
    float look[3] = {}, eye[3] = {}, zoom = 0;
};

// Uniform block 0: the view in rows 0 to 3, the projection in rows 4 to 7.
struct View {
    float clip[16];  // both of them
    float look[3], eye[3], zoom;
    explicit View(const float block[32]) : zoom(std::fabs(block[21])) {
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++) {
                clip[r * 4 + c] = 0;
                for (int k = 0; k < 4; k++) clip[r * 4 + c] += block[16 + r * 4 + k] * block[k * 4 + c];
            }
        for (int c = 0; c < 3; c++) {
            look[c] = -block[8 + c];
            eye[c] = -(block[c] * block[3] + block[4 + c] * block[7] + block[8 + c] * block[11]);
        }
    }
};

// Leaves and cloth move in the vertex shader: a tenth and 0.25 m more on every side.
inline Bounds with_room(Bounds b) {
    for (int k = 0; k < 3; k++) {
        const float more = (b.hi[k] - b.lo[k]) * 0.1f + 0.25f;
        b.lo[k] -= more, b.hi[k] += more;
    }
    return b;
}

// `worlds`: a matrix of 16 floats for each copy. `wide`: the screen's width for its height.
inline Seen look_at(const View& view, const Bounds& b, const float* worlds, uint32_t copies, float wide = 16.0f / 9) {
    Seen s;
    std::copy(view.look, view.look + 3, s.look), std::copy(view.eye, view.eye + 3, s.eye), s.zoom = view.zoom;
    float e[4] = {1e9f, -1e9f, 1e9f, -1e9f};
    s.outside = copies > 0;
    float room = 1;  // how much of the box is not room (with_room)
    if (b.hi[0] > b.lo[0]) {
        float raw = 0, all = 0;
        for (int k = 0; k < 3; k++) {
            const float d = b.hi[k] - b.lo[k], r = std::max(0.0f, (d - 0.5f) / 1.2f);
            raw += r * r, all += d * d;
        }
        room = std::sqrt(raw / all);
    }
    for (uint32_t n = 0; n < copies; n++) {
        const float* w = worlds + n * 16;
        float m[16];
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++)
                m[r * 4 + c] = view.clip[r * 4] * w[c] + view.clip[r * 4 + 1] * w[4 + c] + view.clip[r * 4 + 2] * w[8 + c] + view.clip[r * 4 + 3] * w[12 + c];
        int beyond[5] = {};
        float at[4] = {1e9f, -1e9f, 1e9f, -1e9f};
        for (int k = 0; k < 8; k++) {
            const float p[3] = {k & 1 ? b.hi[0] : b.lo[0], k & 2 ? b.hi[1] : b.lo[1], k & 4 ? b.hi[2] : b.lo[2]};
            const auto row = [&](int r) { return m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + m[r * 4 + 3]; };
            const float x = row(0), y = row(1), d = row(3);
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(d)) return Seen{};
            beyond[0] += x < -1.02f * d, beyond[1] += x > 1.02f * d, beyond[2] += y < -1.02f * d, beyond[3] += y > 1.02f * d, beyond[4] += d <= 0;
            if (d < 0.01f) {
                s.behind = true;
                continue;
            }
            at[0] = std::min(at[0], x / d), at[1] = std::max(at[1], x / d), at[2] = std::min(at[2], y / d), at[3] = std::max(at[3], y / d);
        }
        for (int k = 0; k < 4; k += 2) e[k] = std::min(e[k], at[k]), e[k + 1] = std::max(e[k + 1], at[k + 1]);
        s.size = std::max({s.size, (at[1] - at[0]) * wide / 2 * room, (at[3] - at[2]) / 2 * room});
        if (std::none_of(beyond, beyond + 5, [](int c) { return c == 8; })) s.outside = false;
    }
    if (s.behind) s.size = 0;
    std::copy(e, e + 4, s.edge);
    s.known = copies > 0;
    return s;
}

// Whether a part of it that was beyond an edge of the screen `then` may be on it `now`.
inline bool came_in(const Seen& then, const Seen& now) {
    if (!then.known || !now.known || now.outside) return false;
    if (then.outside) return true;
    if (then.behind || now.behind) {  // no edges to go by: only straight ahead and closer bring nothing in
        float turned = 0, ahead = 0, moved = 0;
        for (int k = 0; k < 3; k++) {
            const float t = now.look[k] - then.look[k], d = now.eye[k] - then.eye[k];
            turned += t * t, ahead += d * now.look[k], moved += d * d;
        }
        const float aside = moved - ahead * ahead;
        return turned > 0.003f * 0.003f || ahead < -0.03f || aside > 0.03f * 0.03f || now.zoom < then.zoom * 0.999f;
    }
    constexpr float kEnough = 0.004f;  // 2-3 pixels at 1344x756
    return (then.edge[0] < -1 && now.edge[0] > then.edge[0] + kEnough) || (then.edge[1] > 1 && now.edge[1] < then.edge[1] - kEnough) ||
           (then.edge[2] < -1 && now.edge[2] > then.edge[2] + kEnough) || (then.edge[3] > 1 && now.edge[3] < then.edge[3] - kEnough);
}

// Another picture altogether: a cut, or the camera put behind the player.
inline bool cut_between(const Seen& then, const Seen& now) {
    float turned = 0, moved = 0;
    for (int k = 0; k < 3; k++) {
        const float t = now.look[k] - then.look[k], d = now.eye[k] - then.eye[k];
        turned += t * t, moved += d * d;
    }
    return turned > 0.35f * 0.35f || moved > 5 * 5;
}

}  // namespace nx::nvn
