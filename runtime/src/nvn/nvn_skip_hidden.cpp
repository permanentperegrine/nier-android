// NX_SKIP_HIDDEN=1, the launcher's "Skip hidden objects". In the city ruins of NieR about 55-70% of the draws that fill the
// scene's depth left no pixel, and 97-99% of them left none in the next frame either (docs/nvn/android-perf/THOR-2612.md). Each costs
// the replay ~9 us and the GPU its vertices, twice: it is drawn once for the depth and again for the light.
//
// Told apart by where they stand: an object is its mesh and the matrices of its instances, which are in one uniform in both passes. One
// that moves is a new one in every frame and is always drawn. Build 58 did not have this and left out only 155 of the ~310 hidden ones,
// as all copies of a mesh had to be hidden. That still counts too, for those whose place is not known or whose instances change:
//
// The objects of a mesh are tested with occlusion queries in one submit of kEvery. When none of them left a pixel in kNeeded tests in
// a row they are left out, of the depth and of the lit scene, which must agree: depth without light would be a black hole. All
// objects of the mesh, because the game may draw them in another order in the next frame, or in the other pass.
// - The tests go on: the depth pass draws them without writing depth, and the scene still leaves them out. Build 57 drew them
//   as always for that one frame, so a tree that came into view flashed: there for the test, gone until its result was known.
//   Now a thing that comes into view is up to kEvery submits late, and those its result is under way.
// - One that shows up after having been left out must stay hidden for four times as many tests before it is left out again.
// - When several show up at once the camera is turning: everything is drawn for the next kShowAll submits.
// - When there are more or fewer objects of a mesh than in the submit before, all of them start again.
// Where the mesh's box is on the screen is known for most (nvn_skip_bounds.h). Outside the view an object leaves no pixel either, and in
// builds 58 to 65 it came back late when the camera turned to it (the player saw it at the edge of the view). So with a known box:
// - Wholly outside: left out at once. It is still tested, and a vertex shader that puts pixels on the screen from there is not trusted again.
// - Part of it came in over an edge since its last test: drawn, until a test has seen that part too.
// - A cut to another picture: everything is drawn for the next kShowAll submits, before any result says so.
// NX_SHOW_NEAR=1: when several show up at once only what is near them on the screen is drawn for the next kShowAll submits. Everything is
// drawn only when kMany or more show up. In the city ruins after the
// Goliath assault everything was drawn in 12-27% of the frames, ~400 draws more each, in a place where the GPU has nothing to spare.
// NX_SKIP_HIDDEN=2: also what leaves no pixel in a shadow map (44-49% of its draws), by place and part of the map only. A shadow that
// comes into view can be as late as an object.
#include "nvn_skip_hidden.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "nvn_draw_state.h"

namespace nx::nvn {

using namespace vk;

namespace {

constexpr uint64_t kEvery = 4, kShowAll = 12;
constexpr uint32_t kSeveral = 4, kMany = 24;
constexpr float kNear = 0.1f;  // of half the screen, on every side (tests/skip_hidden_test.cpp: the least drawn for the same holes)
constexpr uint8_t kNeeded = 3, kNeededMost = 96;
constexpr uint32_t kQueries = 2048;
constexpr int kSlots = 6;             // submits whose results can be under way
constexpr uint64_t kForgotten = 600;  // submits without the mesh

struct Thing {
    uint32_t life = 0;      // results of tests before the last start do not count
    uint8_t hidden = 0;     // tests in a row without a pixel, up to needed
    uint8_t needed = kNeeded;
    bool tested = false;
    Seen seen;              // when it was last found hidden
};
struct Mesh {
    std::vector<Thing> objects;
    uint64_t submit = 0;               // the last one it was drawn in
    uint32_t seen = 0, before = 0;     // how many of it in that submit so far, and in the one before
    bool left_out = false;             // in that submit
    uint64_t kept = 0;                 // the last submit in which one was drawn although left_out
    uint64_t scene_submit = 0;
    uint32_t scene_seen = 0, scene_before = 0;
};
struct Placed {
    uint32_t life = 0;
    uint8_t hidden = 0, needed = kNeeded;
    bool tested = false, left_out = false;
    uint64_t submit = 0;
    Seen seen;
};
struct Key {
    uint64_t a, b;
    bool operator==(const Key&) const = default;
};
struct KeyHash {
    size_t operator()(const Key& k) const { return size_t((k.a * 0x9E3779B97F4A7C15ull) ^ (k.b * 0xC2B2AE3D27D4EB4Full >> 7)); }
};

// Draws come in nearly the same order in every frame, so each entry knows which one was asked for after it the last time, for each of
// the two walks (what fills depth, and the scene). A look that finds it there hashes nothing, and the one after it is on its way into the
// cache by then: in build 61's profile the looks were ~7% of the replay, nearly all of it waiting for memory.
template <class V>
class Entries {
public:
    V& get(const Key& k, int walk) {
        if (Node* n = followed(k, walk)) return n->value;
        return step(&*map_.try_emplace(k).first, walk)->value;
    }
    V* find(const Key& k, int walk) {
        if (Node* n = followed(k, walk)) return &n->value;
        const auto it = map_.find(k);
        return it == map_.end() ? nullptr : &step(&*it, walk)->value;
    }
    V* peek(const Key& k) {  // out of turn
        const auto it = map_.find(k);
        return it == map_.end() ? nullptr : &it->second.value;
    }
    template <class F>
    void erase_if(F&& gone) {
        std::erase_if(map_, [&](const auto& e) { return gone(e.second.value); });
        age_++, last_[0] = last_[1] = nullptr;  // nothing is followed to what was erased
    }

private:
    struct Node {
        V value;
        const Key* key = nullptr;
        Node* next[2] = {};
        uint64_t age[2] = {};
    };
    Node* followed(const Key& k, int walk) {
        Node* const from = last_[walk];
        if (!from || from->age[walk] != age_ || !(*from->next[walk]->key == k)) return nullptr;
        return moved(from->next[walk], walk);
    }
    Node* step(std::pair<const Key, Node>* e, int walk) {
        e->second.key = &e->first;
        if (Node* from = last_[walk]) from->next[walk] = &e->second, from->age[walk] = age_;
        return moved(&e->second, walk);
    }
    Node* moved(Node* n, int walk) {
        last_[walk] = n;
        if (n->age[walk] == age_) {
            const char* const at = reinterpret_cast<const char*>(n->next[walk]) - sizeof(Key);
            for (size_t k = 0; k < sizeof(Node) + sizeof(Key); k += 64) __builtin_prefetch(at + k);
        }
        return n;
    }
    std::unordered_map<Key, Node, KeyHash> map_;
    Node* last_[2] = {};
    uint64_t age_ = 1;
};
enum { kFilling, kScene };  // walks
Entries<Mesh> g_meshes;
Entries<Placed> g_placed;
std::unordered_set<const void*> g_distrusted;  // vertex shaders
Seen g_camera;            // of the last submit that had one
uint64_t g_camera_submit = 0;

struct Test {
    Key mesh;
    uint32_t object = 0, life = 0;
    Key place{};
    uint32_t place_life = 0;
    bool placed = false, in_mesh = true, shadow = false;
    bool left_out = false;  // drawn for the test only
    Seen seen;
    const void* shader = nullptr;
};
struct Slot {
    VkQueryPool pool = VK_NULL_HANDLE;
    std::vector<Test> tests;
    uint64_t serial = 0;
    bool waiting = false;
};
Slot g_slots[kSlots];
Slot* g_slot = nullptr;    // the submit's; null: no tests in this one
uint64_t g_submit = 1;
uint64_t g_show_until = 0;
struct Place {  // where something showed up
    float edge[4];
    uint64_t until;
};
std::vector<Place> g_near;     // NX_SHOW_NEAR
uint64_t g_near_until = 0;
Test g_testing;
Mesh* g_testing_mesh = nullptr;     // of g_testing, until the next draw
Placed* g_testing_place = nullptr;
bool g_test_next = false;  // the draw skip_draw just let through
bool g_unseen = false;     // and it is not to be seen

struct {
    uint64_t submits = 0, draws[4] = {}, left_out[4] = {}, known = 0, tests = 0, appeared = 0, show_all = 0, outside = 0, came_in = 0, cuts = 0, near_frames = 0, near = 0;
} g_stats;

// Whether something showed up near it lately. What has no edges to go by is drawn.
bool near_shown(const Seen& s) {
    if (g_submit >= g_near_until || s.outside) return false;
    if (!s.known || s.behind) return true;
    return std::any_of(g_near.begin(), g_near.end(), [&](const Place& p) {
        return g_submit < p.until && s.edge[0] < p.edge[1] && s.edge[1] > p.edge[0] && s.edge[2] < p.edge[3] && s.edge[3] > p.edge[2];
    });
}

void read_results() {
    std::vector<uint64_t> pixels;
    for (int turn = 0; turn < kSlots; turn++) {  // the oldest first
        Slot* s = nullptr;
        for (Slot& x : g_slots)
            if (x.waiting && frame_completed() >= x.serial && (!s || x.serial < s->serial)) s = &x;
        if (!s) return;
        s->waiting = false;
        pixels.assign(s->tests.size(), 1);
        if (pixels.empty()) continue;
        if (p_vkGetQueryPoolResults(vk_device(), s->pool, 0, uint32_t(pixels.size()), pixels.size() * 8, pixels.data(), 8, VK_QUERY_RESULT_64_BIT) !=
            VK_SUCCESS)
            continue;
        uint32_t appeared = 0, shadows = 0;
        std::vector<Place> places;
        for (size_t k = 0; k < pixels.size(); k++) {
            const Test& t = s->tests[k];
            bool came = false;
            if (pixels[k] && t.seen.outside && g_distrusted.insert(t.shader).second)
                log("nvn: hidden objects: a mesh that should be outside the view left %llu pixels; its vertex shader's boxes are not used", (unsigned long long)pixels[k]);
            const auto result = [&](auto& o) {
                if (!pixels[k]) {
                    o.hidden = std::min<uint8_t>(o.hidden + 1, o.needed), o.seen = t.seen;
                    return;
                }
                if (o.hidden >= o.needed && t.left_out) came = true, o.needed = std::min<uint8_t>(o.needed * 4, kNeededMost);
                o.hidden = 0;
            };
            if (t.placed)
                if (Placed* o = g_placed.peek(t.place); o && o->life == t.place_life) result(*o);
            const bool alone = came;
            if (t.in_mesh)
                if (Mesh* m = g_meshes.peek(t.mesh); m && t.object < m->objects.size() && m->objects[t.object].life == t.life)
                    result(m->objects[t.object]);
            if (t.shadow) shadows += alone;
            else if (came) {
                appeared++;
                if (t.seen.known && !t.seen.behind)
                    places.push_back({{t.seen.edge[0] - kNear, t.seen.edge[1] + kNear, t.seen.edge[2] - kNear, t.seen.edge[3] + kNear}, g_submit + kShowAll});
            }
        }
        g_stats.appeared += appeared + shadows;
        if (appeared < (g_submit < g_near_until ? 1 : kSeveral)) continue;
        if (!perf_show_near() || appeared >= kMany || (places.empty() && appeared >= kSeveral)) {
            g_show_until = g_submit + kShowAll;
            continue;
        }
        std::erase_if(g_near, [](const Place& p) { return p.until <= g_submit; });
        g_near.insert(g_near.end(), places.begin(), places.end());
        if (appeared >= kSeveral) g_near_until = g_submit + kShowAll;
    }
}

void report() {
    const double n = double(g_stats.submits);
    log("nvn: hidden objects per frame: left out %.0f of %.0f draws that fill the depth (%.0f with a known place), %.0f of %.0f of the scene, %.0f of %.0f "
        "into shadow maps; %.0f tested, %.2f came into view, everything drawn in %.0f%% of the frames; %.0f outside the view, %.1f drawn as they came in "
        "over its edge, %llu cuts; %.0f%% of the frames with only what is near drawn, %.1f such draws",
        double(g_stats.left_out[1]) / n, double(g_stats.draws[1]) / n, double(g_stats.known) / n, double(g_stats.left_out[2]) / n,
        double(g_stats.draws[2]) / n, double(g_stats.left_out[3]) / n, double(g_stats.draws[3]) / n,
        double(g_stats.tests) / n, double(g_stats.appeared) / n, 100.0 * double(g_stats.show_all) / n, double(g_stats.outside) / n,
        double(g_stats.came_in) / n, (unsigned long long)g_stats.cuts,
        100.0 * double(g_stats.near_frames) / n, double(g_stats.near) / n);
    g_stats = {};
}

uint64_t g_left_out = 0;  // in this submit

}  // namespace

bool skip_hidden_on() { return perf_skip_hidden() > 0; }
bool skip_shadows_on() { return perf_skip_hidden() > 1; }
uint64_t skip_place(const void* matrices, uint64_t size, uint64_t of) {
    const auto* p = static_cast<const uint8_t*>(matrices);
    uint64_t h = of * 0x9E3779B97F4A7C15ull ^ size;
    for (uint64_t at = 0; at + 8 <= size; at += 8) {
        uint64_t v;
        std::memcpy(&v, p + at, 8);
        h = (h ^ v) * 0x9FB21C651E98DF25ull, h ^= h >> 32;
    }
    return h | 1;
}
bool skip_hidden_possible() {
    return !render_pass_objects();
}
bool depth_write_dynamic() {
    static const bool v = [] {
        if (!skip_hidden_possible()) return false;
        const char* e = std::getenv("NX_DEPTH_WRITE");
        const bool dynamic = e && (e[0] == 'd' || e[0] == 'p') ? e[0] == 'd' : is_turnip();
        log("nvn/vk: depth writes %s", dynamic ? "set for each draw" : "fixed in the pipelines");
        return dynamic;
    }();
    return v;
}

void skip_begin_submit(VkCommandBuffer cb, uint64_t serial) {
    static bool was = false;
    g_test_next = g_unseen = false, g_slot = nullptr, g_left_out = 0;
    if (!skip_hidden_on()) {
        if (was) {
            const auto all = [](const auto&) { return true; };
            g_meshes.erase_if(all), g_placed.erase_if(all), g_camera_submit = 0, g_near_until = 0;
        }
        was = false;
        return;
    }
    was = true;
    g_submit++;
    read_results();
    g_stats.show_all += g_submit < g_show_until, g_stats.near_frames += g_submit < g_near_until;
    if (++g_stats.submits == 600) report();
    if (g_submit % 64 == 0) g_placed.erase_if([](const Placed& p) { return p.submit + 8 < g_submit; });
    if (g_submit % kForgotten == 0) g_meshes.erase_if([](const Mesh& m) { return m.submit + kForgotten < g_submit; });
    for (Slot& s : g_slots) {
        if (s.waiting) continue;
        uint32_t used = uint32_t(s.tests.size());  // the others are reset since the last time
        if (!s.pool) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_OCCLUSION, qi.queryCount = kQueries;
            if (p_vkCreateQueryPool(vk_device(), &qi, nullptr, &s.pool) != VK_SUCCESS) return;
            used = kQueries;
        }
        if (used) p_vkCmdResetQueryPool(cb, s.pool, 0, used);
        s.tests.clear(), s.serial = serial, s.waiting = true;
        g_slot = &s;
        return;
    }
}

static void scene_count(Mesh& m) {
    if (m.scene_submit != g_submit) m.scene_before = m.scene_submit + 1 == g_submit ? m.scene_seen : 0, m.scene_submit = g_submit, m.scene_seen = 0;
    m.scene_seen++;
}

bool skip_draw(const SkipDraw& d) {
    g_test_next = g_unseen = false;
    if (d.pass == SkipPass::None) return false;
    g_stats.draws[int(d.pass)]++;
    const Key key{d.indices, (uint64_t(d.count) << 32 | uint32_t(d.base)) ^ uint64_t(d.instances) << 20};
    const Key place{key.a ^ d.place, key.b + d.place};
    const Seen seen = d.seen.known && !g_distrusted.count(d.shader) ? d.seen : Seen{};
    if (seen.known && g_camera_submit != g_submit) {
        if (g_camera_submit && cut_between(g_camera, seen)) g_show_until = g_submit + kShowAll, g_stats.cuts++;
        g_camera = seen, g_camera_submit = g_submit;
    }
    Placed* p = nullptr;  // its own; not in the scene
    if (d.place && d.pass != SkipPass::Scene) {
        p = &g_placed.get(place, kFilling);
        if (p->submit != g_submit) {
            if (p->submit + 1 != g_submit) p->life++, p->hidden = 0, p->tested = false;  // it was away
            p->submit = g_submit;
            p->left_out = p->hidden >= p->needed && (g_submit >= g_show_until || d.pass == SkipPass::Shadow);
            if (p->left_out && came_in(p->seen, seen)) p->left_out = false, g_stats.came_in++;
            if (p->left_out && d.pass != SkipPass::Shadow && near_shown(seen)) p->left_out = false, g_stats.near++;
            if (seen.outside) p->left_out = true, g_stats.outside++;
        }
    }
    const bool turn = (g_submit + (KeyHash{}(d.place ? place : key) >> 20)) % kEvery == 0, room = g_slot && g_slot->tests.size() < kQueries;
    g_testing_place = p;
    if (d.pass == SkipPass::Shadow) {
        if (!p) return false;
        if (room && (turn || !p->tested)) g_test_next = true, g_unseen = p->left_out, g_testing = {{}, 0, 0, place, p->life, true, false, true, p->left_out, {}, nullptr};
        g_stats.left_out[3] += p->left_out && !g_test_next, g_left_out += p->left_out && !g_test_next;
        return p->left_out && !g_test_next;
    }
    if (d.pass == SkipPass::Scene) {
        if (d.place)
            if (const Placed* at = g_placed.find(place, kScene); at && at->submit == g_submit && at->left_out) {
                g_stats.left_out[2]++, g_left_out++;
                if (Mesh* m = g_meshes.find(key, kScene)) scene_count(*m);
                return true;
            }
        Mesh* const known = g_meshes.find(key, kScene);
        if (!known) return false;
        Mesh& m = *known;
        scene_count(m);
        // More of them in the scene than in the depth: some draw no depth first.
        if (m.scene_seen > m.seen || m.submit != g_submit || m.scene_before != m.before || m.kept == g_submit || m.seen != m.before || !m.left_out) return false;
        g_stats.left_out[2]++, g_left_out++;
        return true;
    }
    Mesh& m = g_meshes.get(key, kFilling);
    g_testing_mesh = &m;
    if (m.submit != g_submit) {
        const uint32_t last = m.submit + 1 == g_submit ? m.seen : 0;
        if (last != m.before || last != m.objects.size()) {  // more or fewer than in the one before that
            for (Thing& o : m.objects) o.life++, o.hidden = 0, o.tested = false;
            m.objects.resize(last);
        }
        m.before = last, m.submit = g_submit, m.seen = 0;
        m.left_out = last && g_submit >= g_show_until && std::all_of(m.objects.begin(), m.objects.end(), [](const Thing& o) { return o.hidden >= o.needed; });
    }
    const uint32_t n = m.seen++;
    if (n >= m.objects.size()) m.objects.resize(n + 1);
    const bool settled = n < m.before;
    bool left_out = p && p->left_out;
    if (!left_out && settled && m.left_out) {
        left_out = !came_in(p && p->hidden ? p->seen : m.objects[n].seen, seen) && !near_shown(seen);
        if (!left_out) m.kept = g_submit;  // the scene must not leave it out then
    }
    g_stats.known += p != nullptr;
    if (room && ((settled || p) && (turn || (settled && !m.objects[n].tested) || (p && !p->tested))))
        g_test_next = true, g_unseen = left_out, g_testing = {key, n, m.objects[n].life, place, p ? p->life : 0, p != nullptr, settled, false, left_out, seen, d.shader};
    if (!left_out) return false;
    g_stats.left_out[1] += !g_test_next, g_left_out += !g_test_next;
    return !g_test_next;
}

bool skip_unseen() { return g_unseen; }

uint64_t skip_left_out() { return g_left_out; }

int32_t skip_test_begin(VkCommandBuffer cb) {
    if (!g_test_next) return -1;
    g_test_next = false;
    if (g_testing.in_mesh) g_testing_mesh->objects[g_testing.object].tested = true;
    if (g_testing.placed) g_testing_place->tested = true;
    p_vkCmdBeginQuery(cb, g_slot->pool, uint32_t(g_slot->tests.size()), 0);  // not precise: any pixel is enough
    g_slot->tests.push_back(g_testing);
    g_stats.tests++;
    return int32_t(g_slot->tests.size() - 1);
}

void skip_test_end(VkCommandBuffer cb, int32_t query) {
    if (query >= 0) p_vkCmdEndQuery(cb, g_slot->pool, uint32_t(query));
}

}  // namespace nx::nvn
