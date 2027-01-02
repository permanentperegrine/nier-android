// The part of minimap_marks.h that is in the game's code. All of it runs on the thread on which the game builds its minimap.
#include <algorithm>
#include <cmath>
#include <cstring>

#include <nx/runtime.h>

#include "marker_quest.h"
#include "minimap_marks.h"
#include "platform.h"

namespace nier::live {

namespace {

using namespace nx;

// Offsets in the main module and in the game's objects; minimap_code_known() has looked at the code that uses them.
constexpr uint64_t kWindow = 0x6bc870;       // answers the rectangle: left, top, bottom, right from +8 on, y up
constexpr uint64_t kObjective = 0x8014e0;    // (minimap, place, size, from the player, in the world, kind; an area's radius)
constexpr uint64_t kOther = 0x801c14;        // (minimap, place, from the player, in the world, kind, at any height)
constexpr uint64_t kList = 0x6c61d8;         // (drawing, icons, how many)
constexpr uint64_t kListFrom = 0x7fea40, kOtherOfList = 0x800224;  // where two of their calls return to
constexpr uint64_t kOfEntity[2] = {0x7ff200, 0x7ffae0}, kOfList = 0x7fffb4;
constexpr uint64_t kEntityHandle = 0xad8;
constexpr uint64_t kObjectOf = 0x61ca14, kQuest = 0xc8, kState = 0xcc;  // marker_quest.cpp
constexpr uint64_t kMiddle = 0x12c39f8, kScales[2] = {0x12c39f0, 0x12c3a08};  // where the pointers to them are
constexpr uint64_t kFarthest = 0x801d9c;     // mov w8, #400.0f
constexpr uint64_t kPlayerAt = 0x13a0, kWorld = 0x13e0;  // in the minimap: the player on its map, and the map of the world (4 rows)
constexpr uint32_t kIcon = 0x20;             // bytes: x, y, .., size at 0x10, alpha, kind
constexpr int kStory = 2;
constexpr float kEndless = 100000;
constexpr uint32_t kIcons = 150;             // the game's room for them

uint64_t g_base = 0, g_window = 0, g_objective = 0, g_other = 0, g_list = 0;
std::function<bool()> g_wide;
thread_local bool t_endless = false;   // for the call that is being made
thread_local bool t_wide = false;      // as it was with this frame's first icon
thread_local uint64_t t_frame = ~0ull;
thread_local std::vector<MinimapMark> t_found;
thread_local uint64_t t_minimap = 0;
alignas(16) uint8_t g_rectangle[0x20];

bool wide() {
    // The same for all of a frame.
    if (const uint64_t frame = g_frame.load(std::memory_order_relaxed); frame != t_frame) t_frame = frame, t_wide = g_wide && g_wide();
    return t_wide;
}

void window_hook(CPU& c) {
    call(c, g_window);
    if (!t_endless && !wide()) return;
    // The same object with the edges far away: the callers only read it.
    const uint64_t middle = ld<uint64_t>(g_base + kMiddle), own = uint64_t(g_rectangle);
    const float x = ld<float>(middle), y = ld<float>(middle + 4);
    std::memcpy(g_rectangle, reinterpret_cast<const void*>(c.x[0]), 8);
    const float edges[4] = {x - kEndless, y + kEndless, y - kEndless, x + kEndless};
    std::memcpy(g_rectangle + 8, edges, sizeof edges);
    c.x[0] = own;
}

int quest_at(CPU& c, uint64_t handle) {
    if (!handle || !ld<uint64_t>(handle)) return use::kNoQuest;
    c.x[0] = handle;
    call(c, g_base + kObjectOf);
    const uint64_t object = c.x[0];
    if (!object) return use::kNoQuest;
    return ld<uint32_t>(object + kState) == uint32_t(use::kNewQuest) ? use::kNewQuest : use::quest_number(ld<uint32_t>(object + kQuest));
}

void objective_hook(CPU& c) {
    const uint64_t from = c.x[30] - g_base, place = c.x[1], rest = c.x[3];
    t_minimap = c.x[0];
    uint64_t args[6];
    for (int k = 0; k < 6; k++) args[k] = c.x[k];
    const auto radius = c.v[0];
    const int kind = int(uint32_t(c.x[5]));
    uint32_t before[4];  // its place from the player; `place` is often the same memory
    for (int k = 0; k < 4; k++) before[k] = ld<uint32_t>(rest + uint64_t(k) * 4);
    MinimapMark m;
    m.objective = true, m.kind = kind, m.radius = radius.f32[0];
    const bool all = wide();
    t_endless = true;
    call(c, g_objective);
    t_endless = false;
    uint64_t shown = c.x[0] & 1;
    // An area whose middle is in the window has no icon, and that is where it is. Without an end the window has them all:
    // there its icon is wanted for when it is out of the second screen's view.
    if (!shown && m.radius > 0 && kind < 0x14) shown = all;
    m.true_x = ld<float>(place), m.true_y = ld<float>(place + 4);
    if (!all) {
        for (int k = 0; k < 4; k++) st<uint32_t>(rest + uint64_t(k) * 4, before[k]);
        for (int k = 0; k < 6; k++) c.x[k] = args[k];
        c.v[0] = radius;
        call(c, g_objective);
        shown = c.x[0] & 1;
    }
    m.x = ld<float>(place), m.y = ld<float>(place + 4);
    if (shown) {
        if (kind == kStory) m.quest = 0;
        else if (from == kOfEntity[0] || from == kOfEntity[1]) m.quest = quest_at(c, c.x[28] + kEntityHandle);
        else if (from == kOfList) m.quest = quest_at(c, ld<uint64_t>(c.x[21] + 8) + c.x[28] * 0x30 + 0x10);  // an entry of the list
        if (t_found.size() > 4 * kIcons) t_found.clear();
        t_found.push_back(m);
    }
    c.x[0] = shown;
}

void other_hook(CPU& c) {
    t_minimap = c.x[0];
    if (c.x[30] - g_base == kOtherOfList && wide()) c.x[5] = 1;  // also on another floor, as the pause menu's map has them
    call(c, g_other);
}

// MinimapFrame::world, by asking the game's own function about the player's place and two near it.
void place_world(CPU& c, MinimapFrame& f, float mid_x, float mid_y) {
    if (!t_minimap) return;  // no icon came by in this frame
    alignas(16) float place[4], rest[4], size[4] = {1, 1, 1, 1};
    double turned[3][2];
    for (int k = 0; k < 3; k++) {
        const float at[4] = {k == 0 ? 100.0f : 0.0f, 0, k == 1 ? 100.0f : 0.0f, 1};
        std::memcpy(rest, at, sizeof rest), std::memcpy(place, at, sizeof place);
        c.x[0] = t_minimap, c.x[1] = uint64_t(place), c.x[2] = uint64_t(size), c.x[3] = uint64_t(rest), c.x[4] = uint64_t(rest), c.x[5] = 0xd;
        c.v[0] = {};
        t_endless = true;
        call(c, g_objective);
        t_endless = false;
        turned[k][0] = (double(place[0]) - mid_x) / 100, turned[k][1] = (double(place[1]) - mid_y) / 100;
    }
    const double det = turned[0][0] * turned[1][1] - turned[1][0] * turned[0][1];
    if (!(f.scale > 0) || std::hypot(turned[2][0], turned[2][1]) > 0.001 || std::fabs(std::fabs(det) / (double(f.scale) * f.scale) - 1) > 0.02) return;  // a map that is no plane
    const auto row = [&](int r, int k) { return double(ld<float>(t_minimap + kWorld + uint64_t(r * 16 + k * 4))); };
    for (int r = 0; r < 2; r++) {
        const double a = turned[0][r], b = turned[1][r];
        f.world[3 * r] = a * row(0, 0) + b * row(0, 2), f.world[3 * r + 1] = a * row(2, 0) + b * row(2, 2);
        f.world[3 * r + 2] = a * (row(3, 0) - ld<float>(t_minimap + kPlayerAt)) + b * (row(3, 2) - ld<float>(t_minimap + kPlayerAt + 8));
    }
    f.placed = true;
}

void list_hook(CPU& c) {
    if (c.x[30] - g_base != kListFrom) return call(c, g_list);
    const uint64_t drawing = c.x[0], icons = c.x[1];
    uint32_t count = std::min(uint32_t(c.x[2]), kIcons);
    const uint64_t middle = ld<uint64_t>(g_base + kMiddle);
    const float mid_x = ld<float>(middle), mid_y = ld<float>(middle + 4);
    MinimapFrame f;
    f.wide = wide(), f.frame = g_frame.load(std::memory_order_relaxed), f.time = plat::monotonic_ns();
    f.scale = ld<float>(ld<uint64_t>(g_base + kScales[0])) * ld<float>(ld<uint64_t>(g_base + kScales[1]));
    for (uint32_t k = 0; icons && k < count; k++) {
        const uint64_t at = icons + k * kIcon;
        MinimapMark m;
        m.x = ld<float>(at), m.y = ld<float>(at + 4), m.kind = int(ld<uint32_t>(at + 0x18));
        m.true_x = m.x, m.true_y = m.y;
        const auto o = std::find_if(t_found.begin(), t_found.end(), [&](const MinimapMark& t) { return t.kind == m.kind && t.x == m.x && t.y == m.y; });
        if (o != t_found.end()) m = *o, t_found.erase(o);
        m.x -= mid_x, m.true_x -= mid_x, m.y -= mid_y, m.true_y -= mid_y;
        f.marks.push_back(m);
    }
    const size_t all = f.marks.size();
    place_world(c, f, mid_x, mid_y);
    t_minimap = 0;
    if (all > kMostMarks) {  // the game would take the first ones, and the objectives are the last
        const std::vector<size_t> order = nearest_marks(f.marks);
        std::vector<MinimapMark> left;
        for (size_t k = 0; k < order.size(); k++) {
            if (order[k] != k) std::memmove(reinterpret_cast<void*>(icons + k * kIcon), reinterpret_cast<const void*>(icons + order[k] * kIcon), kIcon);
            left.push_back(f.marks[order[k]]);
        }
        f.marks = std::move(left), count = uint32_t(f.marks.size());
    }
    t_found.clear();
    static int logged = 0;
    static size_t most = 0;
    static bool was = false;
    if ((logged == 0 || f.wide != was || all > most + 20) && logged++ < 40) {
        was = f.wide, most = std::max(most, all);
        const uint64_t rect = ld<uint64_t>(g_base + 0x12c3a00);
        log("live: the minimap's own icons at frame %llu: %zu, %zu of them objectives, %s; its window %.1f %.1f to %.1f %.1f around %.1f %.1f, %.4f for a metre",
            (unsigned long long)f.frame, all, size_t(std::count_if(f.marks.begin(), f.marks.end(), [](const MinimapMark& m) { return m.objective; })),
            f.wide ? "without an edge" : "in its window", double(ld<float>(rect + 8)), double(ld<float>(rect + 12)), double(ld<float>(rect + 20)),
            double(ld<float>(rect + 16)), double(mid_x), double(mid_y), double(f.scale));
    }
    minimap_frames().push(std::move(f));
    c.x[0] = drawing, c.x[1] = icons, c.x[2] = count;
    call(c, g_list);
}

}  // namespace

MinimapFrames& minimap_frames() {
    static MinimapFrames frames;
    return frames;
}

void set_minimap_wide(std::function<bool()> wide) { g_wide = std::move(wide); }

void install_minimap(uint64_t base, const std::function<uint32_t(uint64_t)>& word) {
    const bool known = minimap_code_known(word);
    if (known) {
        g_base = base;
        g_list = hook_function(base + kList, list_hook);
        g_objective = hook_function(base + kObjective, objective_hook);
        g_other = hook_function(base + kOther, other_hook);
        g_window = hook_function(base + kWindow, window_hook);
        const uint32_t farther = 0x52a8b008;  // mov w8, #4096.0f: the window is what ends it
        patch_instruction(base + kFarthest, &farther, 1);
    }
    log("live: the minimap's icons as the game places them: %s", !known ? "not known, unexpected code" : g_list && g_objective && g_other && g_window ? "known" : "its code cannot be changed");
}

}  // namespace nier::live
