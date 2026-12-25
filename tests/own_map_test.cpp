// games/nier/own_map.cpp on numbers recorded from the game:
//   g++ -std=c++20 -O2 -Igames/nier tests/own_map_test.cpp games/nier/own_map.cpp -o /tmp/own_map_test && /tmp/own_map_test
#include <cmath>
#include <cstdio>

#include "own_map.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

static MapQuad quad(uint64_t id, float a, float b, float x, float y, float half_x, float half_y, int size) {
    MapQuad q;
    q.picture = id;
    const float m[6] = {a, b, x, -b, a, y};
    std::copy(m, m + 6, q.m);
    if (half_x) q.left = -half_x, q.top = -half_y, q.right = half_x, q.bottom = half_y;
    else q.right = q.bottom = float(size);
    q.texture_width = q.texture_height = size;
    return q;
}

int main() {
    const uint64_t ms = 1'000'000;
    // Frame 8585: three maps side by side, the player's mark, and the camera. 9455: the camera elsewhere.
    const std::vector<MapQuad> seen = {quad(1, 0.9817f, 0.1903f, -1217.56f, 488.53f, 0, 0, 1024),
                                       quad(2, 0.9817f, 0.1903f, -209.61f, 291.64f, 0, 0, 1024),
                                       quad(3, 0.9817f, 0.1903f, 789.5f, 96.48f, 0, 0, 1024),
                                       quad(4, -0.133f, 0.687f, 1438.93f, 754.5f, 25, 17, 1024),
                                       quad(5, 0.687f, 0.133f, 1447.68f, 762.78f, 10, 10, 1024)};
    const float view[12] = {0.182f, 0.019f, -0.983f, 0, -0.463f, 0.884f, -0.068f, 0, 0.867f, 0.468f, 0.169f, 0};
    const float later[12] = {0.409f, -0.018f, 0.913f, 0, 0.332f, 0.934f, -0.131f, 0, -0.85f, 0.357f, 0.388f, 0};
    // Its one icon, as it was drawn: 540, 244.2 to 560.8, 265 from the middle of the screen. And one elsewhere.
    MapQuad icon;
    icon.icon = true, icon.picture = 7;
    const float at[6] = {1, 0, 800, 0, 1, 450};
    std::copy(at, at + 6, icon.m);
    icon.left = 540, icon.top = 244.2f, icon.right = 560.8f, icon.bottom = 265;
    MapQuad far = icon;
    far.left = 0, far.right = 20;
    OwnMap iconed;
    auto with = seen;
    with.push_back(icon), with.push_back(far);
    iconed.take(with, view, 1);
    auto marked = iconed.now();
    check(marked.size() == 6 && !OwnMap::is_map(marked[5]) && std::fabs(marked[5].m[2] + 89.6f) < 0.01f &&
              std::fabs(marked[5].m[5] + 55.4f) < 0.01f && std::fabs(marked[5].right - 10.4f) < 0.01f,
          "an icon in its place, not one outside the map");
    iconed.take({}, later, 2);
    marked = iconed.now();
    check(marked[5].m[0] == 1 && marked[5].m[1] == 0 && std::fabs(std::hypot(marked[5].m[2], marked[5].m[5]) - 105.3f) < 0.5f &&
              marked[5].m[2] > 0, "turned around the player, but upright");
    OwnMap map;
    check(map.now().empty(), "nothing before the first map");
    uint64_t t = 0;
    for (int k = 0; k < 20; k++) map.take(seen, view, t += 33 * ms);
    auto now = map.now();
    check(map.live() && map.turns() && now.size() == 5, "the game's map as it is, known to turn with the camera");
    check(std::fabs(now[0].m[2] + kMapX - seen[0].m[2]) < 0.01f && std::fabs(now[0].m[5] + kMapY - seen[0].m[5]) < 0.01f, "in its place");
    const float px = now[3].m[2] - 8 * now[3].m[0], py = now[3].m[5] - 8 * now[3].m[3];
    check(std::hypot(px, py) < 0.3f, "the player in the middle");

    // Going: a plain picture for the maps, faded. Then nothing, and the camera turns.
    MapQuad plain = quad(9, 1, 0, kMapX, kMapY, 114, 114, 8);
    plain.fade = 0.38f;
    for (int k = 0; k < 10; k++) map.take({plain, seen[3]}, view, t += 33 * ms);
    for (int k = 0; k < 300; k++) map.take({}, later, t += 33 * ms);
    now = map.now();
    check(!map.live() && now.size() == 5, "kept while the game hides it");
    const float angle = std::atan2(now[0].m[1], now[0].m[0]) * 57.29578f;
    std::printf("map at %.1f degrees; the game had it at 155.7 with that camera\n", double(angle));
    check(std::fabs(angle - 155.7f) < 1, "turned with the camera");
    check(std::hypot(now[3].m[2] - 8 * now[3].m[0], now[3].m[5] - 8 * now[3].m[3]) < 0.3f, "around the player");
    // The map's texel under the player is the same as before.
    const auto texel = [](const MapQuad& q, float& u, float& v) {
        const float d = q.m[0] * q.m[4] - q.m[1] * q.m[3];
        u = (-q.m[2] * q.m[4] + q.m[1] * q.m[5]) / d, v = (-q.m[0] * q.m[5] + q.m[3] * q.m[2]) / d;
    };
    float u0, v0, u1, v1;
    MapQuad before = seen[2];
    before.m[2] -= kMapX, before.m[5] -= kMapY;
    texel(before, u0, v0), texel(now[2], u1, v1);
    check(std::hypot(u0 - u1, v0 - v1) < 0.6f, "over the same place");

    // In a menu for long, then a place without a map: the plain picture, not going.
    plain.fade = 1;
    for (int k = 0; k < 100; k++) map.take({plain}, nullptr, t += 33 * ms, false);
    check(map.now().size() == 5, "kept in a menu");
    for (int k = 0; k < 100; k++) map.take({plain, seen[3]}, view, t += 33 * ms);
    now = map.now();
    check(now.empty(), "a place without a map");

    // No minimap at all: kept while the camera circles the player, not when it goes on, and a cut is no way.
    auto from = [&](float x, float turn, float* v) {  // the camera at x, 0, 0
        const float r[9] = {std::cos(turn), 0, std::sin(turn), 0, 1, 0, -std::sin(turn), 0, std::cos(turn)};
        for (int k = 0; k < 3; k++) v[4 * k] = r[3 * k], v[4 * k + 1] = r[3 * k + 1], v[4 * k + 2] = r[3 * k + 2], v[4 * k + 3] = -r[3 * k] * x;
    };
    float eye[12];
    from(500, 0.3f, eye), map.take(seen, eye, t += 33 * ms);
    for (int k = 0; k < 600; k++) from(500 + 8 * std::sin(0.05f * float(k)), 0.05f * float(k), eye), map.take({}, eye, t += 33 * ms);
    check(map.now().size() == 5, "kept while the camera circles");
    from(-900, 0, eye), map.take({}, eye, t += 33 * ms);
    for (int k = 0; k < 100; k++) from(-900 + 0.3f * float(k), 0, eye), map.take({}, eye, t += 33 * ms);
    check(map.now().size() == 5, "and after a cut");
    for (int k = 100; k < 150; k++) from(-900 + 0.3f * float(k), 0, eye), map.take({}, eye, t += 33 * ms);
    check(map.now().empty(), "not when the player walks on without one");
    map.take(seen, eye, t += 33 * ms);
    check(map.now().size() == 5, "back with the game's");

    // The open world, frame 20255: pieces around their own middle, some without a picture yet, a right angle from the camera.
    auto piece = [](uint64_t id, float x, float y, int size) {
        return quad(id, -0.327f, 0.211f, x, y, 512, 512, size);
    };
    const std::vector<MapQuad> open = {piece(20, 1217.36f, 2305.53f, 8), piece(21, 1529.86f, 1088.34f, 1024),
                                       piece(22, 1195.95f, 872.88f, 1024), piece(23, 1745.32f, 754.44f, 1024),
                                       piece(24, 1411.42f, 538.97f, 1024), quad(4, 0.05f, 0.698f, 1440.4f, 754.42f, 25, 17, 1024)};
    const float open_view[12] = {-0.84f, 0, 0.542f, 0, 0.036f, 0.998f, 0.057f, 0, -0.541f, 0.067f, -0.838f, 0};
    map.take(open, open_view, t += 33 * ms);
    now = map.now();
    check(map.live() && map.turns() && now.size() == 5 && now[0].picture == 21 && now[4].picture == 4, "the open world's pieces are a map");
    auto moved = open;
    for (MapQuad& q : moved)
        if (q.right > 500) q.m[2] += 30;
    map.take(moved, open_view, t += 33 * ms);
    check(std::fabs(map.now()[0].m[2] - now[0].m[2] - 30) < 0.01f, "it moves on with the player");
    for (int k = 0; k < 600; k++) map.take(moved, open_view, t += 33 * ms);  // straight on for long
    check(map.turns(), "still known to turn");
    for (int k = 0; k < 10; k++) map.take({}, later, t += 33 * ms);
    const float open_angle = std::atan2(map.now()[0].m[1], map.now()[0].m[0]) * 57.29578f;
    check(std::fabs(std::remainder(open_angle - (147.2f + 155.9f + 122.8f), 360.0f)) < 1.5f, "and turned with the camera when kept");

    // A quick turn with the map a frame behind.
    OwnMap quick;
    for (int k = 0; k < 40; k++) {
        const float a = 0.09f * float(k), v[12] = {std::sin(a), 0, -std::cos(a)}, b = a - 0.09f;
        quick.take({quad(1, std::cos(b), std::sin(b), 900, 300, 0, 0, 1024)}, v, t += 16 * ms);
    }
    check(quick.turns(), "a map one frame behind the camera turns with it");

    // The prologue's map is at another angle than the camera, whatever that does: it is not turned.
    OwnMap other;
    std::vector<MapQuad> fixed = {quad(6, 0.46f, 0.196f, 1272.03f, 692.5f, 0, 0, 512)};
    for (int k = 0; k < 60; k++) {
        const float a = 0.02f * float(k), v[12] = {std::sin(a), 0, -std::cos(a)};
        other.take(fixed, v, t += 110 * ms);
    }
    check(!other.turns(), "a map that does not follow the camera");
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed != 0;
}
