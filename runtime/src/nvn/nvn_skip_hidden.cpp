// NX_SKIP_HIDDEN=1, the launcher's "Skip hidden objects". In the city ruins of NieR about 55-70% of the draws that fill the
// scene's depth left no pixel, and 97-99% of them left none in the next frame either (docs/nvn/android-perf/THOR-2612.md). Each costs
// the replay ~9 us and the GPU its vertices, twice: it is drawn once for the depth and again for the light.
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
// Not the shadow maps: only 40-60 draws of a frame could be left out there, and a shadow that comes late shows as well.
#include "nvn_skip_hidden.h"

#include <algorithm>
#include <cstdlib>
#include <unordered_map>
#include <vector>

#include "nvn_draw_state.h"

namespace nx::nvn {

using namespace vk;

namespace {

constexpr uint64_t kEvery = 4, kShowAll = 12;
constexpr uint8_t kNeeded = 3, kNeededMost = 96;
constexpr uint32_t kQueries = 2048;
constexpr int kSlots = 6;             // submits whose results can be under way
constexpr uint64_t kForgotten = 600;  // submits without the mesh

struct Thing {
    uint32_t life = 0;      // results of tests before the last start do not count
    uint8_t hidden = 0;     // tests in a row without a pixel, up to needed
    uint8_t needed = kNeeded;
    bool tested = false;
};
struct Mesh {
    std::vector<Thing> objects;
    uint64_t submit = 0;               // the last one it was drawn in
    uint32_t seen = 0, before = 0;     // how many of it in that submit so far, and in the one before
    bool left_out = false;             // in that submit
    uint64_t scene_submit = 0;
    uint32_t scene_seen = 0, scene_before = 0;
};
struct Key {
    uint64_t a, b;
    bool operator==(const Key&) const = default;
};
struct KeyHash {
    size_t operator()(const Key& k) const { return size_t((k.a * 0x9E3779B97F4A7C15ull) ^ (k.b * 0xC2B2AE3D27D4EB4Full >> 7)); }
};
std::unordered_map<Key, Mesh, KeyHash> g_meshes;

struct Test {
    Key mesh;
    uint32_t object = 0, life = 0;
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
Key g_testing{};
uint32_t g_testing_object = 0;
bool g_test_next = false;  // the draw skip_draw just let through
bool g_unseen = false;     // and it is not to be seen

struct {
    uint64_t submits = 0, draws[3] = {}, left_out[3] = {}, tests = 0, appeared = 0, show_all = 0;
} g_stats;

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
        uint32_t appeared = 0;
        for (size_t k = 0; k < pixels.size(); k++) {
            const Test& t = s->tests[k];
            const auto it = g_meshes.find(t.mesh);
            if (it == g_meshes.end() || t.object >= it->second.objects.size()) continue;
            Thing& o = it->second.objects[t.object];
            if (o.life != t.life) continue;
            if (!pixels[k]) {
                o.hidden = std::min<uint8_t>(o.hidden + 1, o.needed);
                continue;
            }
            if (o.hidden >= o.needed) appeared++, o.needed = std::min<uint8_t>(o.needed * 4, kNeededMost);
            o.hidden = 0;
        }
        g_stats.appeared += appeared;
        if (appeared >= 4) g_show_until = g_submit + kShowAll;
    }
}

void report() {
    const double n = double(g_stats.submits);
    log("nvn: hidden objects per frame: left out %.0f of %.0f draws that fill the depth, %.0f of %.0f of the scene; %.0f tested, %.2f came into view, "
        "everything drawn in %.0f%% of the frames",
        double(g_stats.left_out[1]) / n, double(g_stats.draws[1]) / n, double(g_stats.left_out[2]) / n, double(g_stats.draws[2]) / n,
        double(g_stats.tests) / n, double(g_stats.appeared) / n, 100.0 * double(g_stats.show_all) / n);
    g_stats = {};
}

uint64_t g_left_out = 0;  // in this submit

}  // namespace

bool skip_hidden_on() { return perf_skip_hidden(); }
bool skip_hidden_possible() {
    static const bool v = [] {
        const char *set = std::getenv("NX_SKIP_HIDDEN"), *test = std::getenv("NX_PERF_TEST");
        return (set && set[0] == '1') || (test && test[0] == '1');
    }();
    return v;
}

void skip_begin_submit(VkCommandBuffer cb, uint64_t serial) {
    static bool was = false;
    g_test_next = g_unseen = false, g_slot = nullptr, g_left_out = 0;
    if (!skip_hidden_on()) {
        if (was) g_meshes.clear();
        was = false;
        return;
    }
    was = true;
    g_submit++;
    read_results();
    g_stats.show_all += g_submit < g_show_until;
    if (++g_stats.submits == 600) report();
    if (g_submit % kForgotten == 0) std::erase_if(g_meshes, [](const auto& m) { return m.second.submit + kForgotten < g_submit; });
    for (Slot& s : g_slots) {
        if (s.waiting) continue;
        if (!s.pool) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_OCCLUSION, qi.queryCount = kQueries;
            if (p_vkCreateQueryPool(vk_device(), &qi, nullptr, &s.pool) != VK_SUCCESS) return;
        }
        p_vkCmdResetQueryPool(cb, s.pool, 0, kQueries);
        s.tests.clear(), s.serial = serial, s.waiting = true;
        g_slot = &s;
        return;
    }
}

bool skip_draw(const SkipDraw& d) {
    g_test_next = g_unseen = false;
    if (d.pass == SkipPass::None) return false;
    g_stats.draws[int(d.pass)]++;
    const Key key{d.indices, (uint64_t(d.count) << 32 | uint32_t(d.base)) ^ uint64_t(d.instances) << 20};
    if (d.pass == SkipPass::Scene) {
        const auto it = g_meshes.find(key);
        if (it == g_meshes.end()) return false;
        Mesh& m = it->second;
        if (m.scene_submit != g_submit) m.scene_before = m.scene_submit + 1 == g_submit ? m.scene_seen : 0, m.scene_submit = g_submit, m.scene_seen = 0;
        // More of them in the scene than in the depth: some draw no depth first.
        if (++m.scene_seen > m.seen || m.submit != g_submit || m.scene_before != m.before || !m.left_out) return false;
        g_stats.left_out[2]++, g_left_out++;
        return true;
    }
    Mesh& m = g_meshes[key];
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
    if (settled && ((g_submit + (KeyHash{}(key) >> 20)) % kEvery == 0 || !m.objects[n].tested) && g_slot && g_slot->tests.size() < kQueries)
        g_test_next = true, g_unseen = m.left_out, g_testing = key, g_testing_object = n;
    if (!settled || !m.left_out) return false;
    g_stats.left_out[1] += !g_test_next, g_left_out += !g_test_next;
    return !g_test_next;
}

bool skip_unseen() { return g_unseen; }

uint64_t skip_left_out() { return g_left_out; }

int32_t skip_test_begin(VkCommandBuffer cb) {
    if (!g_test_next) return -1;
    g_test_next = false;
    Thing& o = g_meshes[g_testing].objects[g_testing_object];
    o.tested = true;
    p_vkCmdBeginQuery(cb, g_slot->pool, uint32_t(g_slot->tests.size()), 0);  // not precise: any pixel is enough
    g_slot->tests.push_back({g_testing, g_testing_object, o.life});
    g_stats.tests++;
    return int32_t(g_slot->tests.size() - 1);
}

void skip_test_end(VkCommandBuffer cb, int32_t query) {
    if (query >= 0) p_vkCmdEndQuery(cb, g_slot->pool, uint32_t(query));
}

}  // namespace nx::nvn
