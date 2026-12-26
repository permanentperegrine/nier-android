// "Skip hidden objects" (nvn_skip_bounds.h): objects of random points, a camera that turns, walks, steps aside or zooms. What is
// said to be outside the view has no point on the screen, and a point that comes onto the screen over its edge is announced (nearly
// always: in a wide turn a box can grow over the top edge while a part of it sinks into view).
#include "nvn/nvn_skip_bounds.h"

#include <cstdio>
#include <random>
#include <vector>

using namespace nx::nvn;

namespace {

struct Camera {
    float yaw = 0, pitch = 0, x = 0, y = 1.6f, z = 0, zoom = 1.8f;
    void block(float b[32]) const {
        const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
        const float r[3][3] = {{cy, 0, -sy}, {sy * sp, cp, cy * sp}, {sy * cp, -sp, cy * cp}};  // right, up, back
        for (int k = 0; k < 3; k++) {
            for (int c = 0; c < 3; c++) b[k * 4 + c] = r[k][c];
            b[k * 4 + 3] = -(r[k][0] * x + r[k][1] * y + r[k][2] * z);
        }
        const float rest[20] = {0, 0, 0, 1, zoom * 9 / 16, 0, 0, 0, 0, zoom, 0, 0, 0, 0, 0, 0.1f, 0, 0, -1, 0};
        std::copy(rest, rest + 20, b + 12);
    }
};

// Screen place of a point; false: behind the eye.
bool on_screen(const float b[32], const float p[3], float& x, float& y) {
    float v[3];
    for (int k = 0; k < 3; k++) v[k] = b[k * 4] * p[0] + b[k * 4 + 1] * p[1] + b[k * 4 + 2] * p[2] + b[k * 4 + 3];
    if (v[2] >= -0.05f) return false;
    x = b[16] * v[0] / -v[2], y = b[21] * v[1] / -v[2];
    return std::fabs(x) <= 1 && std::fabs(y) <= 1;
}

}  // namespace

int main() {
    std::mt19937 rng(7);
    const auto any = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    int failed = 0, outside = 0, came = 0, still = 0, announced_still = 0, entered = 0, looked = 0, missed = 0;
    for (int n = 0; n < 60'000; n++) {
        Camera then{any(-3, 3), any(-0.6f, 0.4f), any(-50, 50), 1.6f, any(-50, 50), 1.8f}, now = then;
        const int move = n % 6;  // 0: stands still, 5: straight ahead
        if (move == 1) now.yaw += any(-0.15f, 0.15f), now.pitch += any(-0.05f, 0.05f);
        if (move == 2) now.x += any(-0.5f, 0.5f), now.z += any(-0.5f, 0.5f);
        if (move == 3) now.zoom *= any(0.8f, 1.2f);
        if (move == 4) now.yaw += any(-0.02f, 0.02f), now.x += any(-0.2f, 0.2f);
        if (move == 5) now.pitch = then.pitch = 0, now.x -= 0.3f * std::sin(then.yaw), now.z -= 0.3f * std::cos(then.yaw);
        const float turn = any(-3, 3), c = std::cos(turn), s = std::sin(turn), size = std::pow(10.0f, any(-0.5f, 1.7f));
        const float world[16] = {c, 0, s, then.x + any(-60, 60), 0, 1, 0, any(-4, 4), -s, 0, c, then.z + any(-60, 60), 0, 0, 0, 1};
        Bounds box{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
        std::vector<float> points;
        for (int k = 0; k < 40 * 3; k += 3) {
            const float p[3] = {any(-size, size), any(-1, size / 2), any(-size / 3, size / 3)};
            for (int j = 0; j < 3; j++) box.lo[j] = std::min(box.lo[j], p[j]), box.hi[j] = std::max(box.hi[j], p[j]);
            for (int j = 0; j < 3; j++) points.push_back(world[j * 4] * p[0] + world[j * 4 + 1] * p[1] + world[j * 4 + 2] * p[2] + world[j * 4 + 3]);
        }
        float a[32], b[32];
        then.block(a), now.block(b);
        const Seen before = look_at(View(a), with_room(box), world, 1), after = look_at(View(b), with_room(box), world, 1);
        const bool told = came_in(before, after);
        bool in = false, seen = false;
        for (size_t k = 0; k < points.size(); k += 3) {
            float x0, y0, x1, y1;
            const bool was = on_screen(a, &points[k], x0, y0), is = on_screen(b, &points[k], x1, y1);
            seen |= is, in |= is && !was && std::max(std::fabs(x1), std::fabs(y1)) < 0.98f;
        }
        looked++, outside += after.outside, came += told, entered += in;
        if (after.outside && seen && failed++ < 5) std::printf("FAIL %d: outside, but it has a point on the screen\n", n);
        missed += in && !told;
        if (move == 0) still++, announced_still += told;
    }
    if (announced_still) failed++, std::printf("FAIL: %d of %d announced with a camera that stands still\n", announced_still, still);
    if (missed * 50 > entered) failed++, std::printf("FAIL: %d of %d came in without a word\n", missed, entered);
    if (entered < 1000 || outside < 1000) failed++, std::printf("FAIL: too few cases\n");
    Camera c1, c2;
    c2.yaw = 1.5f;
    float a[32], b[32];
    c1.block(a), c2.block(b);
    const float one[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -10, 0, 0, 0, 1};
    const Bounds unit{{-1, -1, -1}, {1, 1, 1}};
    if (!cut_between(look_at(View(a), unit, one, 1), look_at(View(b), unit, one, 1))) failed++, std::printf("FAIL: no cut\n");
    if (cut_between(look_at(View(a), unit, one, 1), look_at(View(a), unit, one, 1))) failed++, std::printf("FAIL: a cut of nothing\n");
    {  // 2 m at 10 m, 1.8 times as large as at a right angle: 9 m in front of its near side, the screen is 10 m high
        const float size = look_at(View(a), with_room(unit), one, 1).size;
        if (size < 0.18f || size > 0.26f) failed++, std::printf("FAIL: %.3f of the screen's height\n", size);
        const float two[32] = {1, 0, 0, -5, 0, 1, 0, 0, 0, 0, 1, -10, 0, 0, 0, 1, 1, 0, 0, 5, 0, 1, 0, 0, 0, 0, 1, -100, 0, 0, 0, 1};
        const float both = look_at(View(a), with_room(unit), two, 2).size, far = look_at(View(a), with_room(unit), two + 16, 1).size;
        if (both < 0.18f || both > 0.32f || far > 0.022f || far < 0.015f) failed++, std::printf("FAIL: copies of %.3f and %.3f\n", both, far);
    }
    std::printf("%d looked at, %d outside, %d with something coming in, %d announced: %s\n", looked, outside, entered, came, failed ? "FAILED" : "ok");
    return failed != 0;
}
