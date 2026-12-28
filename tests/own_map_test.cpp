// games/nier/own_map.cpp on numbers recorded from the game:
//   g++ -std=c++20 -O2 -Igames/nier tests/own_map_test.cpp games/nier/own_map.cpp games/nier/map_icons.cpp -o /tmp/own_map_test && /tmp/own_map_test
#include <algorithm>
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

struct Place2 { double x, y; };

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
    const auto same_place = [&] {  // the first piece's own middle is that of the plane
        const float* m = map.now()[0].m;
        float x, y;
        map.place(100, 50, x, y);
        return std::hypot(x - (100 * m[0] + 50 * m[1] + m[2]), y - (100 * m[3] + 50 * m[4] + m[5])) < 0.1f;
    };
    check(same_place(), "a place on the map is found on it");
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
    check(same_place(), "a place on the map has turned with it");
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

    // The objective out of the game's window. Three recorded frames, 34325 to 34365: its icon is held at the window's upper
    // edge, and the lines from the player to it meet.
    auto held = [](float x, float y, float half) {
        MapQuad q;
        q.icon = true, q.picture = 70;
        const float m[6] = {1, 0, 800, 0, 1, 450};
        std::copy(m, m + 6, q.m);
        q.left = x - 800 - half, q.right = x - 800 + half, q.top = y - 450 - half, q.bottom = y - 450 + half;
        return q;
    };
    OwnMap real;
    real.take({quad(30, 0.317f, -0.948f, 1729.215f, 152.375f, 0, 0, 1024), held(1392.078f, 668, 8)}, nullptr, t += 33 * ms);
    real.take({quad(30, 0.112f, -0.994f, 1834.257f, 249.455f, 0, 0, 1024), held(1412.776f, 668, 8)}, nullptr, t += 33 * ms);
    real.take({quad(30, -0.342f, -0.94f, 2004.595f, 500.582f, 0, 0, 1024), held(1455.199f, 668, 8)}, nullptr, t += 33 * ms);
    now = real.now();
    std::printf("the recorded objective: %.0f %.0f from the player\n", double(now[1].m[2]), double(now[1].m[5]));
    check(real.icons().found() == 1 && now[1].show == MapQuad::kFar && std::hypot(now[1].m[2] - 191, now[1].m[5] + 1156) < 25, "found from its directions");

    // A walk through three pieces of a map, turning, with an objective that the game shows as it does.
    struct Walk {
        OwnMap map;
        uint64_t t = 0;
        double off = 0;  // from the objective's place, on the screen
        void step(double px, double py, double turn, double ox, double oy, float scale) {
            const double c = std::cos(turn) * scale, s = std::sin(turn) * scale;
            std::vector<MapQuad> q;
            for (int k = 0; k < 3; k++) {  // each around its own middle; one is left behind on the way
                const double x = 1024 * k - px, y = 300 * k - py;
                if (std::hypot(x, y) < 1300)
                    q.push_back(quad(uint64_t(40 + k), float(c), float(s), float(1440 + c * x + s * y), float(760 - s * x + c * y), 512, 512, 1024));
            }
            const double x = c * (ox - px) + s * (oy - py), y = -s * (ox - px) + c * (oy - py), half = 8 + 2 * std::sin(double(t));
            const double in = std::min(1.0, (100 - half) / std::max(std::fabs(x), std::fabs(y)));
            MapQuad icon;
            icon.icon = true, icon.picture = 71;
            const float m[6] = {1, 0, 800, 0, 1, 450};
            std::copy(m, m + 6, icon.m);
            icon.left = float(640 + x * in - half), icon.right = float(640 + x * in + half);
            icon.top = float(310 + y * in - half), icon.bottom = float(310 + y * in + half);
            q.push_back(icon);
            map.take(q, nullptr, t += 16'000'000);
            const auto shown = map.now();
            off = std::hypot(shown.back().m[2] - x, shown.back().m[5] - y);
        }
    } walk;
    for (int k = 0; k < 10; k++) walk.step(0, 0, 0.3, 1900, 900, 0.39f);
    check(walk.map.icons().held() == 1 && walk.map.icons().found() == 0 && walk.map.now().back().m[2] > 10000, "far away in its direction before the first step");
    double worst = 0;
    int unknown = 0, last = 0;
    for (int k = 1; k <= 1000; k++) {
        walk.step(1.8 * k, 0.5 * k, 0.3 + 0.01 * k, 1900, 900, 0.39f);
        if (k > 1 && walk.map.icons().found() < walk.map.icons().held()) last = k;
        if (k > 60) worst = std::max(worst, walk.off), unknown += walk.map.icons().found() < walk.map.icons().held();
    }
    std::printf("off by %.2f at most on the way, unknown until step %d\n", worst, last);
    check(worst < 6 && !unknown, "in its real place from the first steps until it is in the window");
    for (int k = 0; k < 3; k++) walk.step(1800, 500, 1, -400, 200, 0.39f);
    check(walk.map.icons().found() == 0, "another objective: unknown again");
    for (int k = 0; k < 10; k++) walk.step(1800, 500, 1, -400, 200, 0.39f);
    for (int k = 0; k < 80; k++) walk.step(1800, 500 - 1.8 * k, 1, -400, 200, 0.39f);
    check(walk.map.icons().found() == 1 && walk.off < 10, "and found");
    // One that walks as well, across: it stays in its direction, at about its distance.
    worst = 0;
    for (int k = 0; k < 300; k++) {
        walk.step(1800, 356, 1, -400 + 1.5 * k, 200 + 1.5 * k, 0.39f);
        worst = std::max(worst, walk.off);
    }
    std::printf("one that walks: off by %.0f at most\n", worst);
    check(walk.map.icons().found() == 1 && walk.map.now().back().m[2] < 10000 && worst < 300, "one that moves is not lost");

    // Two areas, as recorded: near them the game draws a circle of three quads, farther away an icon at the square. The player
    // walks from one to the other, looks around, and goes on; at the end one of them is done.
    OwnMap areas;
    const double at_x[2] = {43, 4}, at_y[2] = {102, -59};
    std::vector<double> seen_at[2];
    bool gone = false, pictures = true;
    int circles = 0;
    size_t most = 0, flashes = 0;
    const auto look = [&](double px, double py, double turn) {
        const double c = std::cos(turn), s = std::sin(turn);
        std::vector<MapQuad> q = {quad(80, float(c), float(s), float(1440 - c * px - s * py), float(760 + s * px - c * py), 512, 512, 1024)};
        for (int k = 0; k < (gone ? 1 : 2); k++) {
            const double x = c * (at_x[k] - px) + s * (at_y[k] - py), y = c * (at_y[k] - py) - s * (at_x[k] - px);
            const double in = 94.8 / std::max(std::fabs(x), std::fabs(y));
            for (int j = 0; j < 3 && in > 0.9; j++) {
                MapQuad ring = quad(pictures ? uint64_t(82 + j) : 0, float(0.577 * c), float(0.577 * s), float(1440 + x), float(760 + y), 71, 71, 1024);
                ring.part = uint64_t(82 + j), ring.fade = 0.6f, ring.alpha = j ? 0.5f : 1;
                q.push_back(ring);
            }
            if (in >= 1) continue;
            MapQuad icon;
            icon.icon = true, icon.picture = 81;
            const float m[6] = {1, 0, 800, 0, 1, 450};
            std::copy(m, m + 6, icon.m);
            icon.left = float(640 + x * in - 5.2), icon.right = float(640 + x * in + 5.2);
            icon.top = float(310 + y * in - 5.2), icon.bottom = float(310 + y * in + 5.2);
            q.push_back(icon);
        }
        areas.take(q, nullptr, t += 16 * ms);
        const auto shown = areas.now();
        most = std::max(most, shown.size());
        circles = 0;
        for (const MapQuad& m : shown) {
            const bool circle = m.right == 71 || m.show == MapQuad::kArea;
            circles += circle;
            if (!m.show && !circle) continue;
            if (std::hypot(m.m[2], m.m[5]) > 5000) flashes++;
            const double x = c * m.m[2] - s * m.m[5] + px, y = s * m.m[2] + c * m.m[5] + py;  // on the ground
            const int k = std::hypot(x - at_x[0], y - at_y[0]) < std::hypot(x - at_x[1], y - at_y[1]) ? 0 : 1;
            seen_at[k].push_back(std::hypot(x - at_x[k], y - at_y[k]));
        }
        return shown;
    };
    for (int k = 0; k < 60; k++) look(0, -60 + 0.5 * k, 0.3);  // near the second, the first is held
    flashes = 0, seen_at[0].clear();
    size_t least = 9;
    int both = 0;
    for (int k = 0; k < 1500; k++) {  // over to the first and back, the camera turning
        const double way = k < 750 ? k : 1500 - k;
        const auto shown = look(5 * std::sin(0.02 * k), -30 + 0.2 * way, 0.3 + 0.8 * std::sin(0.011 * k));
        both += areas.icons().near() == 1 && areas.icons().held() == 1;
        if (k > 700) least = std::min(least, size_t(circles));
    }
    double worst_area = 0;
    for (const auto& s : seen_at) for (double d : s) worst_area = std::max(worst_area, d);
    std::printf("areas: off by %.2f at most, %zu flashes, at least %zu and at most %zu shown\n", worst_area, flashes, least, most);
    check(worst_area < 3 && !flashes && least == 6, "two areas stay where they are, near and far");
    check(both > 100, "near one of them while the other's icon is held");
    look(0, 40, 0.3);
    auto shown = areas.now();
    const auto ring = std::find_if(shown.begin(), shown.end(), [](const MapQuad& m) { return m.right == 71; });
    check(ring != shown.end() && std::fabs(std::hypot(ring->m[0], ring->m[1]) - 0.577f) < 0.001f && std::fabs(ring->alpha - 0.6f) < 0.001f,
          "a circle in its size, as faint as the game's");
    pictures = false;
    for (int k = 0; k < 3; k++) shown = look(0, 40, 0.3);
    check(std::count_if(shown.begin(), shown.end(), [](const MapQuad& m) { return m.show == MapQuad::kArea && std::fabs(m.right - 36.5f) < 0.1f; }) >= 1,
          "one of our own without the game's pictures");
    pictures = true;
    look(0, 100, 0.3), gone = true;  // only the first is left; the player is at the second's place
    for (int k = 0; k < 20; k++) look(4, -59, 0.3);
    check(circles == 3, "one that is done goes at once, the other stays");

    // Icons that are not held: the game draws them in its window only, faint near the border.
    OwnMap others;
    struct Thing { double x, y; bool there; };
    std::vector<Thing> things = {{30, 40, true}, {45, 40, true}, {-60, 10, true}, {200, 0, true}, {20, -30, true}};
    size_t drawn_now = 0;
    const auto go = [&](double px, double py, double turn) {
        const double c = std::cos(turn), s = std::sin(turn);
        std::vector<MapQuad> q = {quad(80, float(c), float(s), float(1440 - c * px - s * py), float(760 + s * px - c * py), 512, 512, 1024)};
        drawn_now = 0;
        for (const Thing& a : things) {
            const double x = c * (a.x - px) + s * (a.y - py), y = c * (a.y - py) - s * (a.x - px), far = std::max(std::fabs(x), std::fabs(y));
            if (!a.there || far > 100) continue;
            MapQuad icon;
            icon.icon = true, icon.picture = 90, icon.alpha = float(std::min(1.0, (110 - far) / 40));
            const float m[6] = {1, 0, 800, 0, 1, 450};
            std::copy(m, m + 6, icon.m);
            icon.left = float(640 + x - 6), icon.right = float(640 + x + 6), icon.top = float(310 + y - 8), icon.bottom = float(310 + y + 8);
            q.push_back(icon), drawn_now++;
        }
        others.take(q, nullptr, t += 16 * ms);
        std::vector<Thing> found;
        for (const MapQuad& m : others.now())
            if (m.icon) found.push_back({c * m.m[2] - s * m.m[5] + px, s * m.m[2] + c * m.m[5] + py, m.alpha > 0.99f && !m.show});
        return found;
    };
    const auto all_right = [&](const std::vector<Thing>& found, size_t count) {
        bool ok = found.size() == count;
        for (const Thing& f : found)
            ok &= f.there && std::any_of(things.begin(), things.end(), [&](const Thing& a) { return a.there && std::hypot(a.x - f.x, a.y - f.y) < 0.1; });
        return ok;
    };
    check(all_right(go(0, 0, 0), 4), "the icons in the window");
    for (int k = 0; k < 300; k++) go(-k, 0, 0.01 * k);
    check(drawn_now == 0 && all_right(go(-300, 0, 1), 4), "kept in their places, and clear, out of the window");
    things[1].there = false;  // one of them is picked up, unseen
    for (int k = 300; k >= -200; k--) go(-k, 0, 0.01 * k);
    check(all_right(go(200, 0, 0), 4), "that one is gone when the player has been there, and a new one is kept");
    for (int k = 0; k < 40; k++) things[3].x += 1, go(200, 0, 0);  // walks, while seen
    for (int k = 0; k < 50; k++) go(200 - 5 * k, 0, 0);
    check(go(-50, 0, 0).size() == 4, "one that moves stays where it was seen last");
    things[3].there = false;
    for (int k = 0; k < 400; k++) go(-50, 0, 0);
    check(go(-50, 0, 0).size() == 4, "for as long as nobody looks there");
    const double there_x = things[3].x, there_y = things[3].y;
    go(there_x, there_y, 0);
    check(go(there_x, there_y, 0).size() == 4, "a frame or two without it say nothing");
    for (int k = 0; k < 60; k++) go(there_x, there_y, 0);
    check(all_right(go(there_x, there_y, 0), 3), "and is gone once the player has");
    // Many of them: the first ones are still there after a long way.
    things.clear();
    for (int k = 0; k < 400; k++) things.push_back({25.0 * k, k % 2 ? 40.0 : -40.0, true});
    others = OwnMap();
    for (int k = 0; k < 100000; k++) go(0.1 * k, 0, 0);
    const auto many = go(9999, 0, 0);
    std::printf("%zu of 400 kept, %d forgotten, %d dropped, %d moves\n", many.size(), others.icons().gone(), others.icons().dropped(), others.icons().kept());
    check(all_right(many, 400), "hundreds are kept");

    // The open world's pieces: the game draws the ones near its window only. A walk from the first over the others, into a
    // building with another map, and back.
    OwnMap wide;
    std::vector<uint64_t> drawn;
    const auto walk_to = [&](double px, double py, uint64_t from, uint64_t renamed = 0) {
        std::vector<MapQuad> q;
        drawn.clear();
        for (int k = 0; k < 16; k++) {
            const double x = 1024 * (k % 4) - px, y = 1024 * (k / 4) - py;
            const uint64_t id = from + uint64_t(k) + (renamed == from + uint64_t(k) ? 100 : 0);
            if (std::max(std::fabs(x), std::fabs(y)) < 900)
                q.push_back(quad(id, 0.39f, 0, float(1440 + 0.39 * x), float(760 + 0.39 * y), 512, 512, 1024)), drawn.push_back(id);
        }
        wide.take(q, nullptr, t += 16 * ms);
        return wide.now();
    };
    const auto places_right = [&](const std::vector<MapQuad>& shown, double px, double py, uint64_t from) {
        return std::all_of(shown.begin(), shown.end(), [&](const MapQuad& q) {
            const int k = int(q.picture - from) % 100;
            return std::hypot(q.m[2] - 0.39 * (1024 * (k % 4) - px), q.m[5] - 0.39 * (1024 * (k / 4) - py)) < 0.05;
        });
    };
    for (int k = 0; k <= 3000; k++) walk_to(k, 0.5 * k, 200);
    auto world = walk_to(3000, 1500, 200);
    std::printf("%zu pieces, the game draws %zu\n", world.size(), drawn.size());
    check(world.size() >= 8 && drawn.size() <= 4 && places_right(world, 3000, 1500, 200), "pieces that the game leaves out stay in their places");
    check(world.back().picture == drawn.back(), "below the game's own");
    const size_t whole = world.size();
    check(walk_to(500, 500, 400).size() <= 4, "none of them in a building");
    world = walk_to(3000, 1500, 200);
    check(world.size() == whole && places_right(world, 3000, 1500, 200), "and all of them are back after it");
    world = walk_to(3000, 1500, 200, drawn.back());
    check(world.size() == whole && places_right(world, 3000, 1500, 200), "a new picture of the same ground replaces the old one");
    // The next start: those pieces are remembered, on another plane, and the player begins at another place of the map.
    {
        auto pieces = wide.icons().pieces();
        std::printf("%zu pieces to keep\n", pieces.size());
        check(pieces.size() >= 8, "the pieces to keep");
        for (MapPiece& p : pieces) p.x += 5000, p.y -= 300;
        wide = OwnMap();
        auto building = pieces;
        for (MapPiece& p : building) p.part += 5000, p.look.picture += 5000;
        wide.remember({building, pieces});
        check(walk_to(1500, 700, 200).size() <= 4, "nothing of it before the map is certain");
        for (int k = 0; k < 40; k++) world = walk_to(1500 + k, 700, 200);
        check(world.size() >= pieces.size() && places_right(world, 1539, 700, 200), "all of the map is back in its places at the next start");
        check(walk_to(1500, 700, 400).size() <= 4, "but not on another map");
        // One of them drawn somewhere else for a moment, with the old picture of the memory it got.
        wide = OwnMap();
        for (int k = 0; k < 100; k++) walk_to(1500, 700, 200);
        const size_t before = wide.icons().pieces().size();
        std::vector<MapQuad> odd;
        for (int k : {5, 6, 9, 10}) odd.push_back(quad(200 + uint64_t(k == 5 ? 10 : k), 0.39f, 0, float(1440 + 0.39 * (1024 * (k % 4) - 1500)), float(760 + 0.39 * (1024 * (k / 4) - 700)), 512, 512, 1024));
        for (int k = 0; k < 3; k++) wide.take(odd, nullptr, t += 16 * ms);
        world = walk_to(1500, 700, 200);
        check(wide.icons().pieces().size() == before && places_right(world, 1500, 700, 200), "one that is elsewhere for a moment moves nothing");
    }

    // The game's list: 60 icons of three kinds over a wide place, in metres, known to a few metres only. The player walks
    // past some. The game draws those of the first two kinds, but not number 5, and none of the third.
    struct Listed { double x, y; uint32_t kind; };
    std::vector<Listed> list;
    std::vector<MapMarker> markers;
    for (int k = 0; k < 60; k++) {
        list.push_back({k * 25.0, k % 2 ? 12.0 : -12.0, uint32_t(k % 3)});
        markers.push_back({list.back().x, list.back().y, list.back().kind, uint64_t(k + 1)});
    }
    OwnMap listed;
    const double scale = 1.8, angle0 = 0.4;
    const auto pass = [&](double metres, bool with_list) {
        const float ca = float(0.39 * std::cos(angle0)), sa = float(0.39 * std::sin(angle0));
        const double px = metres * scale, py = 0;
        const auto put = [&](double x, double y) { return std::pair{float(1440 + ca * (x - px) + sa * (y - py)), float(760 - sa * (x - px) + ca * (y - py))}; };
        const auto [ox, oy] = put(0, 0);
        std::vector<MapQuad> q = {quad(500, ca, sa, ox, oy, 3000, 3000, 1024)};
        for (size_t k = 0; k < list.size(); k++) {
            const auto [x, y] = put(list[k].x * scale + 3, list[k].y * scale - 5);
            if (list[k].kind == 2 || k == 4 || std::max(std::fabs(x - 1440), std::fabs(y - 760)) > 110) continue;
            for (int part = 0; part < 2; part++) {
                MapQuad i;
                i.icon = true, i.picture = i.part = 600 + 10 * list[k].kind + uint64_t(part);
                const float at[6] = {1, 0, x, 0, 1, y + float(part)};
                std::copy(at, at + 6, i.m);
                i.left = i.top = -8, i.right = i.bottom = 8;
                q.push_back(i);
            }
        }
        listed.take(q, nullptr, t += 16 * ms);
        if (with_list) listed.set_markers(markers, scale, 0, 0);
        return listed.now();
    };
    const auto icons_of = [&](const std::vector<MapQuad>& shown, uint64_t from) {
        return std::count_if(shown.begin(), shown.end(), [&](const MapQuad& q) { return q.icon && q.picture == from; });
    };
    check(icons_of(pass(0, true), 600) == 3, "the list says nothing before icons of it were seen");
    for (int k = 0; k < 250; k++) pass(k, k % 30 == 0);
    for (int k = 0; k < 100; k++) pass(250, k % 30 == 0);
    const auto all = pass(250, true);
    const auto c = listed.icons().markers();
    std::printf("listed %d, agree %d, off %.2f %.2f, kinds %d of %d, shown %d, refused %d\n", c.listed, c.agree, c.off_x, c.off_y, c.known_kinds, c.kinds, c.shown, c.refused);
    check(std::fabs(c.off_x - 2.5) < 0.1 && std::fabs(c.off_y + 3.82) < 0.1,  // the middle of the icon's two pictures
          "how far the list's places are off is found");
    check(icons_of(all, 600) == 20 && icons_of(all, 601) == 20 && icons_of(all, 610) == 19 && icons_of(all, 620) == 0,
          "all of the kinds that the game draws are there once, but not the one it does not draw, nor another kind");
    bool right = true;
    for (const MapQuad& q : all) {
        if (!q.icon) continue;
        double nearest = 1e9;
        for (const Listed& l : list) {
            const double x = (l.x - 250) * scale + 3, y = l.y * scale - 5;
            nearest = std::min(nearest, std::hypot(q.m[2] - 0.39 * (std::cos(angle0) * x + std::sin(angle0) * y),
                                                   q.m[5] - double(q.picture % 10) - 0.39 * (std::cos(angle0) * y - std::sin(angle0) * x)));
        }
        right &= nearest < 0.3;
    }
    check(right, "in their places");
    double off = 0;
    int beyond = 0;
    for (const MapQuad& q : all) {
        if (!q.icon || q.picture % 10 || std::hypot(q.m[2], q.m[5]) < 60) continue;
        double nearest = 1e9;
        for (const MapMarker& m : markers) {
            float x, y;
            listed.place(m.x * scale + c.off_x, m.y * scale + c.off_y, x, y);
            nearest = std::min(nearest, double(std::hypot(x - q.m[2], y - q.m[5])));
        }
        off = std::max(off, nearest), beyond++;
    }
    check(beyond > 10 && off < 0.6, "a place of the list is found where its icon is");
    // Objectives that the game holds in its window while the player stands still and only turns the camera: their places
    // are known from before, or from the list, and none of them is there twice.
    {
        const auto still = [&](bool seen_before, bool with_list) {
            OwnMap one;
            const Place2 goals[2] = {{95, 70}, {-40, 130}};
            double worst = 0;
            size_t most = 0, least = 99;
            const auto frame = [&](double px, double py, double turn) {
                const double co = std::cos(turn), si = std::sin(turn);
                std::vector<MapQuad> q = {quad(500, float(co), float(si), float(1440 - co * px - si * py), float(760 + si * px - co * py), 3000, 3000, 1024)};
                for (const Place2& g : goals) {
                    double x = co * (g.x - px) + si * (g.y - py), y = co * (g.y - py) - si * (g.x - px);
                    const double far = std::max(std::fabs(x), std::fabs(y));
                    if (far > 92) x *= 92 / far, y *= 92 / far;
                    MapQuad i;
                    i.icon = true, i.picture = i.part = 800;
                    const float m[6] = {1, 0, float(1440 + x), 0, 1, float(760 + y)};
                    std::copy(m, m + 6, i.m);
                    i.left = i.top = -8, i.right = i.bottom = 8;
                    q.push_back(i);
                }
                one.take(q, nullptr, t += 16 * ms);
                if (with_list) one.set_markers({{95, 70, 4, 1}, {-40, 130, 4, 2}, {600, 600, 4, 3}}, 1, 0, 0, true);
                return one.now();
            };
            for (int k = 0; k < 60 && seen_before; k++) frame(20, 90, 0);  // both in the window
            if (!seen_before) {  // the kind only
                std::vector<MapQuad> look(1);
                look[0].icon = true, look[0].picture = look[0].part = 800, look[0].left = look[0].top = -8, look[0].right = look[0].bottom = 8;
                look[0].m[0] = look[0].m[4] = 1;
                const std::map<uint32_t, std::vector<MapQuad>> taught = {{4, look}};
                frame(0, 0, 0), one.teach(taught);
            }
            for (int k = 0; k < 300; k++) {
                const auto shown = frame(0, 0, 0.02 * k);
                if (k < 60) continue;
                size_t n = 0;
                for (const MapQuad& q : shown) {
                    if (!q.icon) continue;
                    const double co = std::cos(0.02 * k), si = std::sin(0.02 * k), x = co * q.m[2] - si * q.m[5], y = si * q.m[2] + co * q.m[5];
                    if (std::hypot(x, y) > 500) continue;  // the third
                    n++;
                    worst = std::max(worst, std::min(std::hypot(x - goals[0].x, y - goals[0].y), std::hypot(x - goals[1].x, y - goals[1].y)));
                }
                most = std::max(most, n), least = std::min(least, n);
            }
            std::printf("standing still: off by %.1f at most, %zu to %zu icons\n", worst, least, most);
            return worst < 1 && most == 2 && least == 2;
        };
        check(still(true, false), "held icons that were seen in the window before are in their places, once");
        check(still(false, true), "and those that the list has");
        check(still(true, true), "and with both");
    }
    // A far objective without one, of such a kind, on a walk with the camera turning: never at the window's edge as if that
    // were its place, and where it is once the directions say so.
    for (const double speed : {0.0, 0.02, 0.06}) {
        OwnMap one;
        size_t near = 0, off = 0, found = 0;
        for (int k = 0; k < 900; k++) {
            const double turn = speed * k, co = std::cos(turn), si = std::sin(turn), px = 0.3 * k, py = 0;
            const double real_x = co * (420 - px) + si * (160 - py), real_y = co * (160 - py) - si * (420 - px);
            const double in = std::min(1.0, 92 / std::max(std::fabs(real_x), std::fabs(real_y)));
            std::vector<MapQuad> q = {quad(500, float(co), float(si), float(1440 - co * px - si * py), float(760 + si * px - co * py), 3000, 3000, 1024)};
            MapQuad i;
            i.icon = true, i.picture = i.part = 820;
            const float m[6] = {1, 0, float(1440 + real_x * in + 1.7 * co), 0, 1, float(760 + real_y * in - 1.7 * si)};
            std::copy(m, m + 6, i.m);
            i.left = i.top = -8, i.right = i.bottom = 8;
            q.push_back(i);
            one.take(q, nullptr, t += 16 * ms);
            if (k < 60) continue;
            for (const MapQuad& m : one.now()) {
                if (!m.icon) continue;
                const double far = std::hypot(m.m[2], m.m[5]), real = std::hypot(real_x, real_y);
                near += far < 0.6 * real;
                if (far > 5000) continue;
                found++, off += std::hypot(m.m[2] - real_x, m.m[5] - real_y) > 0.15 * real;
            }
        }
        std::printf("a far objective: %zu frames at the edge, %zu with a place, %zu of them off\n", near, found, off);
        check(near < 5 && found > 400 && off < 50, "a far objective whose icon is not in the middle of its quad is not put at the window's edge");
    }
    // The sign of an area, which the game holds at its square's edge while the middle is outside: there in every frame on the
    // way to it, however the camera turns, until the player is in the circle; and again on the way out.
    for (const double speed : {0.0, 0.03, 0.08}) {
        OwnMap one;
        size_t none = 0, twice = 0, off = 0, inside = 0;
        for (int k = 0; k < 1600; k++) {
            const double turn = speed * k, co = std::cos(turn), si = std::sin(turn), px = -400 + 0.5 * k, py = 12, far = std::hypot(px, py);
            const auto see = [&](double x, double y) { return Place2{co * (x - px) + si * (y - py), co * (y - py) - si * (x - px)}; };
            std::vector<MapQuad> q = {quad(500, float(co), float(si), float(1440 - co * px - si * py), float(760 + si * px - co * py), 3000, 3000, 1024)};
            const Place2 area = see(0, 0), who = see(12, 9);
            if (far < 170) q.push_back(quad(810, float(0.8 * co), float(0.8 * si), float(1440 + area.x), float(760 + area.y), 71, 71, 512));
            const auto icon = [&](uint64_t part, double x, double y, float w, float h) {
                MapQuad i;
                i.icon = true, i.picture = i.part = part;
                const float m[6] = {1, 0, float(1440 + x), 0, 1, float(760 + y)};
                std::copy(m, m + 6, i.m);
                i.left = -w, i.right = w, i.top = -h, i.bottom = h;
                q.push_back(i);
            };
            const double most = std::max(std::fabs(area.x), std::fabs(area.y));
            if (most > 92) icon(840, area.x * 92 / most, area.y * 92 / most + (std::fabs(area.y) > std::fabs(area.x) ? 1 : 0), 8, 8);
            if (std::max(std::fabs(who.x), std::fabs(who.y)) < 110) icon(830, who.x, who.y, 7, 9);
            one.take(q, nullptr, t += 16 * ms);
            if (k < 250) continue;
            size_t n = 0;
            for (const MapQuad& m : one.now()) {
                if (m.picture != 840 || m.show == MapQuad::kFarArea) continue;
                n++, off += far < 170 && std::hypot(m.m[2] - area.x, m.m[5] - area.y) > 4;
            }
            if (far > 56) none += n == 0, twice += n > 1;
            if (far < 40) inside += n;
        }
        std::printf("an area's sign: %zu frames without, %zu twice, %zu off, %zu in the circle\n", none, twice, off, inside);
        check(none == 0 && twice == 0 && off < 5 && inside == 0, "an area's sign stays until the player is in the circle");
    }
    // An area that has no icon of its own, with somebody's icon near its middle, which only shows in the window: one circle, in
    // its place, on the way there, past it and away from it while the camera turns.
    for (const double apart : {3.0, 9.0, 14.0, 20.0}) {
        OwnMap one;
        size_t most = 0, none = 0, off = 0;
        for (int k = 0; k < 1500; k++) {
            const double turn = 0.02 * k, co = std::cos(turn), si = std::sin(turn), px = -200 + 0.5 * k, py = 40;
            const auto see = [&](double x, double y) { return Place2{co * (x - px) + si * (y - py), co * (y - py) - si * (x - px)}; };
            std::vector<MapQuad> q = {quad(500, float(co), float(si), float(1440 - co * px - si * py), float(760 + si * px - co * py), 3000, 3000, 1024)};
            const Place2 area = see(0, 0), who = see(apart, 0);
            if (std::hypot(area.x, area.y) < 180) q.push_back(quad(810, float(0.5 * co), float(0.5 * si), float(1440 + area.x), float(760 + area.y), 71, 71, 512));
            if (std::max(std::fabs(who.x), std::fabs(who.y)) < 110) {
                MapQuad i;
                i.icon = true, i.picture = i.part = 830;
                const float m[6] = {1, 0, float(1440 + who.x), 0, 1, float(760 + who.y)};
                std::copy(m, m + 6, i.m);
                i.left = -7, i.right = 7, i.top = -9, i.bottom = 9;
                q.push_back(i);
            }
            one.take(q, nullptr, t += 16 * ms);
            if (k < 100) continue;
            size_t round = 0;
            for (const MapQuad& m : one.now()) {
                if (m.picture != 810 && m.show != MapQuad::kArea) continue;
                round++;
                off += std::hypot(m.m[2] - area.x, m.m[5] - area.y) > 3;
            }
            most = std::max(most, round), none += round == 0;
        }
        std::printf("an area without an icon, somebody %.0f from its middle: up to %zu circles, %zu frames without, %zu off\n", apart, most, none, off);
        check(most == 1 && none == 0 && off == 0, "an area without an icon of its own stays one, in its place");
    }
    // The middle of an icon's quad is a little below its place, so that it does not touch the window's upper and lower edge
    // when the game holds it there. An objective with an area, just outside: one circle, and all of the icon belongs to it.
    // That distance is the same on the screen, or turns with the map.
    for (const double speed : {0.01, 0.06}) for (const bool turns : {false, true}) {
        OwnMap one;
        size_t circles = 0, loose = 0;
        int last_loose = 0;
        for (int k = 0; k < 900; k++) {
            const double turn = speed * k, co = std::cos(turn), si = std::sin(turn);
            double x = co * 105 + si * 48, y = co * 48 - si * 105;
            std::vector<MapQuad> q = {quad(500, float(co), float(si), 1440, 760, 3000, 3000, 1024)};
            q.push_back(quad(810, float(0.5 * co), float(0.5 * si), float(1440 + x), float(760 + y), 71, 71, 512));
            const double real_x = x, real_y = y, far = std::max(std::fabs(x), std::fabs(y));
            if (far > 92) x *= 92 / far, y *= 92 / far;
            {
                MapQuad i;
                i.icon = true, i.picture = i.part = 820;
                const float m[6] = {1, 0, float(1440 + x + (turns ? 1.7 * co : 0)), 0, 1, float(760 + y + (turns ? -1.7 * si : 1.5))};
                std::copy(m, m + 6, i.m);
                i.left = i.top = -8, i.right = i.bottom = 8;
                q.push_back(i);
            }
            one.take(q, nullptr, t += 16 * ms);
            if (k < 60) continue;
            size_t round = 0;
            for (const MapQuad& m : one.now()) {
                round += m.picture == 810 || m.show == MapQuad::kArea;
                if (m.icon && m.show != MapQuad::kFarArea && std::hypot(m.m[2] - real_x, m.m[5] - real_y) > 3) loose++, last_loose = k;
            }
            circles = std::max(circles, round);
        }
        std::printf("an area at the edge: up to %zu circles, %zu frames with the icon beside it, the last is %d\n", circles, loose, last_loose);
        check(circles == 1 && loose < 10 && last_loose < 200, "an icon that is not in the middle of its quad stays with its area all the way round");
    }
    // From a recording: few places near the player, so that nothing but the known scale says where the others are.
    {
        OwnMap few;
        const std::vector<MapMarker> some = {{-157.99, 10.06, 1, 1}, {-178.07, 21.30, 2, 2}, {-9.73, 330.36, 2, 3}, {97.89, 91.18, 3, 4}};
        const double at[2][2] = {{588.62, -662.22}, {551.51, -641.45}};
        const auto stand = [&](double px, double py, double by, bool sure) {
            const auto put = [&](double x, double y) { return std::pair{float(1440 + 0.39 * (x - px)), float(760 + 0.39 * (y - py))}; };
            const auto [ox, oy] = put(0, 0);
            std::vector<MapQuad> q = {quad(500, 0.39f, 0, ox, oy, 3000, 3000, 1024)};
            for (int k = 0; k < 2; k++) {
                const auto [x, y] = put(at[k][0], at[k][1]);
                if (std::max(std::fabs(x - 1440), std::fabs(y - 760)) > 110) continue;
                MapQuad i;
                i.icon = true, i.picture = i.part = 700 + uint64_t(k);
                const float m[6] = {1, 0, x, 0, 1, y};
                std::copy(m, m + 6, i.m);
                i.left = i.top = -8, i.right = i.bottom = 8;
                q.push_back(i);
            }
            few.take(q, nullptr, t += 16 * ms);
            few.set_markers(some, 1024.0 / 560, 877.5 + by, -680.5, sure);
            return few.now();
        };
        for (int k = 0; k < 40; k++) stand(570, -650, 0, false);
        check(few.icons().markers().listed == 0, "two places are not enough when the scale is not sure");
        for (int k = 0; k < 40; k++) stand(570, -650, 0, true);
        const auto shown = stand(570, -650, 0, true);
        const auto far = std::find_if(shown.begin(), shown.end(), [](const MapQuad& q) { return q.icon && q.m[5] > 100; });
        check(few.icons().markers().agree == 2 && icons_of(shown, 701) == 2 && icons_of(shown, 700) == 1, "with a sure one, the far icon of a kind seen here is shown");
        check(far != shown.end() && std::hypot(far->m[2] - (860.23 - 570) * 0.39, far->m[5] - (-76.49 + 650) * 0.39) < 1, "where the game drew it later");

        // The next start of the game: the looks are there before any icon was drawn.
        const auto learned = few.icons().learned();
        check(learned.size() == 2, "two looks to keep");
        few = OwnMap();
        few.teach(learned);
        for (int k = 0; k < 40; k++) stand(-400, 500, 0, true);
        const auto later = stand(-400, 500, 0, true);
        check(few.icons().markers().shown == 3 && icons_of(later, 700) == 1 && icons_of(later, 701) == 2, "all of these kinds are shown at once at the next start");
        for (int k = 0; k < 40; k++) stand(570, -650, 6, true);
        check(few.icons().markers().agree == 2 && std::fabs(few.icons().markers().off_x + 6) < 1, "and still lined up by those that are drawn");
    }
    markers.resize(30);
    pass(250, true);
    check(icons_of(pass(250, true), 600) == 10, "and gone with the game's list");

    {
        MapQuad q;
        q.picture = 5, q.left = q.top = 0, q.right = q.bottom = 1024, q.m[0] = q.m[4] = 1;
        MapQuad moved = q, turned = q, faded = q, near = q;
        moved.m[2] = 0.1f, turned.m[1] = 0.0001f, faded.alpha = 0.9f, near.m[2] = 0.005f;
        check(same_map_picture({q}, {q}) && same_map_picture({q}, {near}) && same_map_picture({}, {}), "looks the same");
        check(!same_map_picture({q}, {moved}) && !same_map_picture({q}, {turned}) && !same_map_picture({q}, {faded}) && !same_map_picture({q}, {q, q}), "does not");
    }
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed != 0;
}
