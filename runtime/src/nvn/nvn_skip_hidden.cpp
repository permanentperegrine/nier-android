// NX_SKIP_HIDDEN=1, the launcher's "Skip hidden objects". In the city ruins of NieR about 55-70% of the draws that fill the
// scene's depth and 40-50% of those into the shadow maps left no pixel, and 97-99% of them left none in the next frame either
// (docs/nvn/android-perf/THOR-2612.md). Each costs the replay ~9 us and the GPU its vertices, twice for the scene: it is drawn once
// for the depth and again for the light.
//
// An object is tested with an occlusion query in one submit of kEvery. One that left no pixel in kNeeded tests in a row is left out,
// but for the submits in which it is tested again. So a thing that comes into view can show up some frames late: kEvery and the
// submits its result is under way. To keep that rare:
// - when several show up at once the camera is turning: everything is drawn for the next kShowAll submits;
// - one that shows up after having been left out must stay hidden for twice as many tests before it is left out again;
// - the lit scene leaves a draw out only when all objects with its mesh were left out of the depth in the same submit. Depth
//   without light would be a black hole; without both, what is behind the object shows. All of them, because nothing says that
//   the scene draws them in the same order as the depth.
// Objects are told apart by their mesh and their number among those with the same mesh. When there are more or fewer of one mesh
// than in the submit before, the numbers may have moved: all of them start again.
#include "nvn_skip_hidden.h"

#include <algorithm>
#include <unordered_map>
#include <vector>

#include "nvn_draw_state.h"

namespace nx::nvn {

using namespace vk;

namespace {

constexpr uint64_t kEvery = 4, kShowAll = 12;
constexpr uint8_t kNeeded = 2, kNeededMost = 32;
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
    uint32_t left_out = 0;             // of those seen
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

struct {
    uint64_t submits = 0, draws[4] = {}, left_out[4] = {}, tests = 0, appeared = 0, show_all = 0, mixed = 0;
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
            if (o.hidden >= o.needed) appeared++, o.needed = std::min<uint8_t>(o.needed * 2, kNeededMost);
            o.hidden = 0;
        }
        g_stats.appeared += appeared;
        if (appeared >= 4) g_show_until = g_submit + kShowAll;
    }
}

void report() {
    const double n = double(g_stats.submits);
    log("nvn: hidden objects per frame: left out %.0f of %.0f draws into shadow maps, %.0f of %.0f that fill the depth, %.0f of %.0f of the scene "
        "(%.0f stay as another one with their mesh shows); %.0f tested, %.2f came into view, everything drawn in %.0f%% of the frames",
        double(g_stats.left_out[1]) / n, double(g_stats.draws[1]) / n, double(g_stats.left_out[2]) / n, double(g_stats.draws[2]) / n,
        double(g_stats.left_out[3]) / n, double(g_stats.draws[3]) / n, double(g_stats.mixed) / n, double(g_stats.tests) / n, double(g_stats.appeared) / n,
        100.0 * double(g_stats.show_all) / n);
    g_stats = {};
}

uint64_t g_left_out = 0;  // in this submit

}  // namespace

bool skip_hidden_on() { return perf_skip_hidden(); }

void skip_begin_submit(VkCommandBuffer cb, uint64_t serial) {
    static bool was = false;
    g_test_next = false, g_slot = nullptr, g_left_out = 0;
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
    g_test_next = false;
    if (d.pass == SkipPass::None) return false;
    g_stats.draws[int(d.pass)]++;
    // The scene looks for its object in the depth's.
    const Key key{d.indices ^ (d.pass == SkipPass::Shadow ? d.target * 0x100000001B3ull : 0),
                  (uint64_t(d.count) << 32 | uint32_t(d.base)) ^ uint64_t(d.instances) << 20};
    if (d.pass == SkipPass::Scene) {
        const auto it = g_meshes.find(key);
        if (it == g_meshes.end()) return false;
        Mesh& m = it->second;
        if (m.scene_submit != g_submit) m.scene_before = m.scene_submit + 1 == g_submit ? m.scene_seen : 0, m.scene_submit = g_submit, m.scene_seen = 0;
        // More of them in the scene than in the depth: some draw no depth first.
        if (++m.scene_seen > m.seen || m.submit != g_submit || m.scene_before != m.before || !m.left_out) return false;
        if (m.left_out != m.seen) {
            g_stats.mixed++;
            return false;
        }
        g_stats.left_out[3]++, g_left_out++;
        return true;
    }
    Mesh& m = g_meshes[key];
    if (m.submit != g_submit) {
        const uint32_t last = m.submit + 1 == g_submit ? m.seen : 0;
        if (last != m.before || last != m.objects.size()) {  // more or fewer than in the one before that
            for (Thing& o : m.objects) o.life++, o.hidden = 0, o.tested = false;
            m.objects.resize(last);
        }
        m.before = last, m.submit = g_submit, m.seen = 0, m.left_out = 0;
    }
    const uint32_t n = m.seen++;
    if (n >= m.objects.size()) m.objects.resize(n + 1);
    Thing& o = m.objects[n];
    const bool due = (g_submit + (KeyHash{}(key) >> 20)) % kEvery == 0;  // all of a mesh at once: the scene needs them all
    const bool settled = n < m.before;
    if (settled && o.hidden >= o.needed && !due && g_submit >= g_show_until) {
        m.left_out++, g_left_out++;
        g_stats.left_out[int(d.pass)]++;
        return true;
    }
    if (settled && (due || !o.tested)) g_test_next = true, g_testing = key, g_testing_object = n;
    return false;
}

uint64_t skip_left_out() { return g_left_out; }

int32_t skip_test_begin(VkCommandBuffer cb) {
    if (!g_test_next) return -1;
    g_test_next = false;
    if (!g_slot || g_slot->tests.size() >= kQueries) return -1;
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
