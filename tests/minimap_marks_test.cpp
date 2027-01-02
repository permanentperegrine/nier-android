// games/nier/minimap_marks.cpp, and the map that is made of it:
//   g++ -std=c++20 -O2 -Igames/nier tests/minimap_marks_test.cpp games/nier/minimap_marks.cpp games/nier/own_map.cpp games/nier/map_icons.cpp -o /tmp/minimap_marks_test && /tmp/minimap_marks_test
// With an argument: the code as lines of "offset word" (hex), taken from one's own game.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include "minimap_marks.h"
#include "own_map.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

static MinimapMark mark(float x, float y, bool objective = false, float radius = 0, int quest = -1) {
    MinimapMark m;
    m.x = m.true_x = x, m.y = m.true_y = y, m.objective = objective, m.radius = radius, m.quest = quest;
    return m;
}

static MapQuad piece(float turn, double player_x, double player_y) {
    MapQuad q;
    q.picture = q.part = 1, q.right = q.bottom = 1024, q.texture_width = q.texture_height = 1024;
    const float c = std::cos(turn), s = std::sin(turn);
    const float m[6] = {c, s, kMapX - float(c * player_x + s * player_y), -s, c, kMapY - float(-s * player_x + c * player_y)};
    std::copy(m, m + 6, q.m);
    return q;
}

static MapQuad drawn(uint64_t picture, float x, float y) {
    MapQuad q;
    q.icon = true, q.picture = q.part = picture;
    const float m[6] = {1, 0, kMapX + x, 0, 1, kMapY + y};
    std::copy(m, m + 6, q.m);
    q.left = q.top = -10, q.right = q.bottom = 10;
    return q;
}

int main(int argc, char** argv) {
    // The game's y goes up. Somebody walks by, seen in five frames.
    MinimapFrames frames;
    for (int k = 0; k < 5; k++) {
        MinimapFrame f;
        f.marks = {mark(10 + 5.0f * float(k), 20), mark(-600, 300 + 4.0f * float(k)), mark(2000, -50, true, 0, 120)};
        frames.push(f);
    }
    std::vector<bool> found;
    auto m = frames.match({{20, -20}, {-600, -308}, {2000, 50}}, &found);
    check(m.size() == 3 && found[0] && found[1] && found[2] && m[0].x == 20 && m[1].y == -308 && m[2].quest == 120 && m[2].objective && !m[0].objective,
          "the quads are found in the frame that they are of");
    check(frames.match({{700, 100}, {20, 400}}).empty(), "another picture's are not");
    m = frames.match({{20, -20}, {-600, -308}, {2000, 50}, {300, 300}, {20, -20}}, &found);
    check(m.empty(), "nor are they when two of five are unknown");
    MinimapFrame twins;
    twins.marks = {mark(50, 60, true, 0, 0), mark(50, 60, true, 0, 300)};
    frames.push(twins);
    m = frames.match({{50, -60}, {50, -60}});
    check(m.size() == 2 && m[0].quest == 0 && m[1].quest == 300, "two at one place are each their own");

    std::vector<MinimapMark> many;
    for (int k = 0; k < 120; k++) many.push_back(mark(float(500 - 4 * k), 0));
    many.push_back(mark(5000, 0, true));
    const auto kept = nearest_marks(many);
    check(kept.size() == 100 && kept.back() == 120 && std::is_sorted(kept.begin(), kept.end()) && std::find(kept.begin(), kept.end(), 0u) == kept.end() &&
              std::find(kept.begin(), kept.end(), 119u) != kept.end(), "of too many, the objective and the nearest stay");

    // The map: a person walks, an objective is far away, another is an area, and the player walks and turns.
    OwnMap map;
    const float view[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, -1, 0};
    std::vector<MapQuad> now;
    const auto count = [&](uint64_t picture) { return std::count_if(now.begin(), now.end(), [&](const MapQuad& q) { return q.icon && q.picture == picture; }); };
    bool single = true, right = true, top = true;
    const double goal_x = 900, goal_y = -400, area_x = 300, area_y = 250;
    for (int k = 0; k < 400; k++) {
        const double px = 500 + k * 0.5, py = 500 + 60 * std::sin(k * 0.05), ex = 520 + k * 1.3, ey = 480 - k * 0.4;
        const float turn = float(k) * 0.01f, c = std::cos(turn), s = std::sin(turn);
        const auto at = [&](double x, double y) { return std::pair{float(c * (x - px) + s * (y - py)), float(-s * (x - px) + c * (y - py))}; };
        const auto e = at(ex, ey), g = at(goal_x, goal_y), a = at(area_x, area_y);
        // As the small window would have the objective, moved to its edge, told where it is.
        const float in = std::min(1.0f, 90 / std::max(std::fabs(g.first), std::fabs(g.second)));
        MapQuad person = drawn(5, e.first, e.second), goal = drawn(6, g.first * in, g.second * in), area = drawn(6, a.first, a.second);
        person.told = goal.told = area.told = goal.objective = area.objective = true;
        goal.move_x = g.first * (1 - in), goal.move_y = g.second * (1 - in), goal.quest = 0;
        area.radius = 40, area.quest = 120;
        std::vector<MapQuad> quads = {piece(turn, px, py), goal, area, person};
        if (k % 50 == 49) quads.resize(1);  // the minimap goes: its icons are not drawn for a frame
        map.take(quads, view, uint64_t(k) * 16'000'000, true, 3);
        now = map.now();
        single &= count(5) == 1 && count(6) == 2;
        const auto& last = now.back();
        top &= last.show == MapQuad::kFar || last.show == MapQuad::kFarArea;
        for (const MapQuad& q : now)
            if (q.show == MapQuad::kFar) right &= std::hypot(q.m[2] - g.first, q.m[5] - g.second) < 0.5f;
        right &= std::count_if(now.begin(), now.end(), [&](const MapQuad& q) { return q.show == MapQuad::kArea && std::hypot(q.m[2] - a.first, q.m[5] - a.second) < 0.5f && std::fabs(q.right - 40) < 0.01f; }) == 1;
    }
    check(single, "each icon once, however it moves, also while the minimap comes or goes");
    check(right, "the objective where it is, and the area's circle");
    check(top, "the objectives are drawn last");
    const auto& o = map.icons().objectives();
    check(o.size() == 2 && std::hypot(o[0].x - o[1].x - (goal_x - area_x), o[0].y - o[1].y - (goal_y - area_y)) < 1 && o[0].quest == 0 && o[1].quest == 120 &&
              std::fabs(o[1].radius - 40) < 0.1, "and known with their quests for a tap");

    // The player stands still: the game's icons fade before its minimap goes, and for a while nothing is drawn.
    for (const float last : {0.03f, 0.0f}) {
        bool strong = true;
        for (int k = 0; k < 40; k++) {
            std::vector<MapQuad> quads = {piece(1, 500, 500), drawn(5, 30, 40), drawn(6, -50, 20)};
            for (size_t n = 1; n < 3; n++) quads[n].told = true, quads[n].alpha = (n == 2 ? 0.5f : 1.0f) * std::max(last, 1 - float(k) / 20);
            if (k >= 30) quads.clear();
            map.take(quads, view, uint64_t(400 + k) * 16'000'000, k < 30, 2);
            now = map.now();
            for (const MapQuad& q : now)
                if (q.icon) strong &= std::fabs(q.alpha - (q.picture == 6 ? 0.5f : 1.0f)) < 0.001f;
            strong &= count(5) == 1 && count(6) == 1;
        }
        check(strong, "the icons stay as they were while the minimap is away");
    }

    // The player's marker: the map has its looks and leaves its place to others, who ask where it is, also for a finger.
    bool there = true, back = true, gone = true;
    for (int k = 0; k < 100; k++) {
        const double px = 700 + 2 * k, py = 520 - k;
        const float turn = 4 + float(k) * 0.02f, c = std::cos(turn), s = std::sin(turn);
        const float mx = float(c * (800 - px) + s * (600 - py)), my = float(-s * (800 - px) + c * (600 - py));
        MapQuad flag = drawn(9, mx, my);
        flag.told = flag.objective = flag.marker = true;
        map.take({piece(turn, px, py), flag}, view, uint64_t(400 + k) * 16'000'000, true, 1);
        now = map.now();
        gone &= count(9) == 0 && map.icons().objectives().empty();
        double x, y, again_x, again_y;
        float at_x, at_y;
        map.icons().on_plane(mx, my, x, y);
        map.place(x, y, at_x, at_y);
        there &= std::hypot(at_x - mx, at_y - my) < 0.01f;
        map.unplace(at_x, at_y, again_x, again_y);
        back &= std::hypot(again_x - x, again_y - y) < 0.01;
    }
    check(gone && map.icons().marker_look().picture == 9, "the player's marker is not among the icons, but how it looks is known");
    check(there && back, "where it is, and the place below a finger");
    map.take({piece(0, 500, 500)}, view, 1, true, 0);
    now = map.now();
    check(now.size() == 1 && map.icons().objectives().empty(), "gone when the game has none");

    // Loading after a save, from a player's log: 300 frames of one picture of something else, and a list some seconds old.
    MinimapTrust trust;
    for (int k = 0; k < 2000; k++) trust.take(false, k < 30, false);
    check(!trust.failed(), "loading says nothing against the icons");
    for (int k = 0; k < 600; k++) trust.take(true, true, k > 20);
    check(!trust.failed(), "nor do the first frames of a map");
    for (int k = 0; k < 200; k++) trust.take(true, true, false);
    check(trust.failed(), "a map with other icons for some seconds does");
    for (int k = 0; k < 100; k++) trust.take(true, true, true);
    check(!trust.failed(), "until they are right again");
    for (int k = 0; k < 20 * 300; k++) trust.take(true, true, k % 300 > 200);
    for (int k = 0; k < 300; k++) trust.take(true, true, true);
    check(trust.failed(), "but not back and forth for ever");

    check(!minimap_code_known([](uint64_t) { return 0u; }), "no other code is taken for it");
    if (argc > 1) {
        std::map<uint64_t, uint32_t> code;
        if (FILE* f = std::fopen(argv[1], "r")) {
            for (unsigned long long at, w; std::fscanf(f, "%llx %llx", &at, &w) == 2;) code[at] = uint32_t(w);
            std::fclose(f);
        }
        const auto word = [&](uint64_t at) { const auto w = code.find(at); return w == code.end() ? 0u : w->second; };
        check(minimap_code_known(word), "the game's code");
        code[0x801d9c] ^= 1 << 10;
        check(!minimap_code_known(word), "but not with another word in it");
    }
    return g_failed != 0;
}
