// NX_PERF_TEST=4, the launcher's "Hidden objects". Would the port save power by leaving out what the game draws but nobody sees?
// Two frames in a row out of every 60 have an occlusion query around each draw into a depth-tested picture, and every 10 s the
// log gets, for the shadow maps and each kind of 3D pass:
// - how many draws and triangles there are, and how many of them left no pixel at all;
// - how many of the draws hidden in the first of the two frames were hidden in the second as well: leaving something out can
//   only be decided from an earlier frame, so this bounds what is safe to skip;
// - how many triangles belong to objects with fewer pixels than triangles, too detailed for their distance;
// - which objects those are.
// An object counts as hidden only when nothing of it passed the depth test when it was drawn. In the passes that fill the depth
// picture one that is covered later still counts as seen, so the scene's passes, which come after, are the ones to read.
#include "nvn_hidden_test.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "nvn_draw_state.h"
#include "platform.h"

namespace nx::nvn {

using namespace vk;
using replay::g_state;

namespace {

constexpr uint32_t kQueries = 6144;  // a submit's draws at most
constexpr uint64_t kEvery = 60;      // submits
constexpr uint64_t kReport = 10'000'000'000ull;

struct Drawn {
    std::string pass, object;
    uint64_t triangles = 0;
};
struct Sample {
    VkQueryPool pool = VK_NULL_HANDLE;
    std::vector<Drawn> draws;
    uint64_t serial = 0;
    bool waiting = false;  // for the GPU
};
Sample g_samples[2];  // two submits in a row
int g_now = -1;       // the sample being recorded
uint64_t g_submits = 0, g_missed = 0, g_reported = 0;

struct Pass {
    uint64_t frames = 0, draws = 0, hidden = 0, triangles = 0, hidden_triangles = 0, small_triangles = 0;
    uint64_t followed = 0, hidden_again = 0;
};
struct Object {
    uint64_t draws = 0, hidden = 0, triangles = 0, wasted = 0, pixels = 0;
};
std::map<std::string, Pass> g_passes;
std::map<std::string, Object> g_objects;  // pass and object

bool on() {
    static const bool v = std::getenv("NX_PERF_TEST") && std::getenv("NX_PERF_TEST")[0] == '4';
    return v;
}

void report() {
    for (const auto& [name, p] : g_passes) {
        const double n = double(std::max<uint64_t>(1, p.frames)), draws = double(std::max<uint64_t>(1, p.draws)), triangles = double(std::max<uint64_t>(1, p.triangles));
        log("hidden test: %s: per frame %.0f draws, %.0f (%.0f%%) without a pixel, %.0f%% of those also in the next frame; %.0f thousand triangles, "
            "%.0f%% without a pixel, %.0f%% more in objects with fewer pixels than triangles (%llu frames)",
            name.c_str(), double(p.draws) / n, double(p.hidden) / n, 100.0 * double(p.hidden) / draws,
            p.followed ? 100.0 * double(p.hidden_again) / double(p.followed) : 0.0, double(p.triangles) / n / 1000, 100.0 * double(p.hidden_triangles) / triangles,
            100.0 * double(p.small_triangles) / triangles, (unsigned long long)p.frames);
    }
    std::vector<std::pair<uint64_t, const std::string*>> most;
    for (const auto& [name, o] : g_objects)
        if (o.wasted) most.push_back({o.wasted, &name});
    std::sort(most.begin(), most.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t k = 0; k < most.size() && k < 15; k++) {
        const Object& o = g_objects[*most[k].second];
        log("hidden test:   %s: %llu draws, %llu without a pixel, %llu triangles and %llu pixels each", most[k].second->c_str(), (unsigned long long)o.draws,
            (unsigned long long)o.hidden, (unsigned long long)(o.triangles / o.draws), (unsigned long long)(o.pixels / o.draws));
    }
    if (g_missed) log("hidden test: %llu draws were not counted (no query left)", (unsigned long long)g_missed);
    g_passes.clear(), g_objects.clear(), g_missed = 0;
}

void read_samples() {
    std::vector<uint64_t> pixels[2];
    for (int s = 0; s < 2; s++) {
        Sample& a = g_samples[s];
        pixels[s].resize(a.draws.size());
        a.waiting = false;
        if (!a.draws.empty() && p_vkGetQueryPoolResults(vk_device(), a.pool, 0, uint32_t(a.draws.size()), pixels[s].size() * 8, pixels[s].data(), 8,
                                                        VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
            return;
    }
    std::map<std::string, bool> hidden[2];  // the n-th draw of an object -> without a pixel
    for (int s = 0; s < 2; s++) {
        std::map<std::string, int> nth;
        std::map<std::string, bool> passes;
        for (size_t k = 0; k < pixels[s].size(); k++) {
            const Drawn& d = g_samples[s].draws[k];
            const std::string key = d.pass + ", " + d.object;
            const uint64_t px = pixels[s][k];
            hidden[s][key + "#" + std::to_string(nth[key]++)] = px == 0;
            Pass& p = g_passes[d.pass];
            if (passes.emplace(d.pass, true).second) p.frames++;
            const bool small = px && px < d.triangles;
            p.draws++, p.triangles += d.triangles, p.hidden += !px, p.hidden_triangles += px ? 0 : d.triangles, p.small_triangles += small ? d.triangles : 0;
            if (g_objects.size() > 20000 && !g_objects.count(key)) continue;
            Object& o = g_objects[key];
            o.draws++, o.hidden += !px, o.triangles += d.triangles, o.pixels += px;
            if (!px || small) o.wasted += d.triangles;
        }
    }
    for (const auto& [key, was] : hidden[0]) {
        const auto it = hidden[1].find(key);
        if (!was || it == hidden[1].end()) continue;
        Pass& p = g_passes[key.substr(0, key.find(", "))];
        p.followed++, p.hidden_again += it->second;
    }
}

}  // namespace

void hidden_begin_submit(VkCommandBuffer cb, uint64_t serial) {
    if (!on()) return;
    g_now = -1;
    const uint64_t at = g_submits++ % kEvery;
    if (g_samples[0].waiting && g_samples[1].waiting && frame_completed() >= g_samples[1].serial) read_samples();
    const uint64_t t = plat::monotonic_ns();
    if (!g_reported) g_reported = t;
    if (t - g_reported >= kReport) g_reported = t, report();
    if (at > 1 || g_samples[at].waiting || (at == 1 && !g_samples[0].waiting)) return;
    Sample& s = g_samples[at];
    if (!s.pool) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_OCCLUSION, qi.queryCount = kQueries;
        if (p_vkCreateQueryPool(vk_device(), &qi, nullptr, &s.pool) != VK_SUCCESS) return;
    }
    p_vkCmdResetQueryPool(cb, s.pool, 0, kQueries);
    s.draws.clear(), s.serial = serial, s.waiting = true;
    g_now = int(at);
}

int32_t hidden_begin_draw(VkCommandBuffer cb, const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t address, uint32_t count,
                          uint32_t instances) {
    if (g_now < 0 || !t.depth || !g_state.depth.depth_test || !g_state.has_viewport) return -1;
    Sample& s = g_samples[g_now];
    if (s.draws.size() >= kQueries) return g_missed++, -1;
    const int w = int(g_state.viewport[2]), h = int(g_state.viewport[3]);
    const GpuImage* color = t.color_count && t.colors[0] ? image_of(t.colors[0]) : nullptr;
    char pass[64], object[96];
    // The scene's resolution changes with the load; the shadow maps are square.
    if (w == h) std::snprintf(pass, sizeof pass, "shadow maps");
    else std::snprintf(pass, sizeof pass, "3D pass of format %d%s%s", color ? int(color->format) : 0, g_state.depth.depth_write ? " that writes depth" : "",
                       g_state.color.blend_enable[0] ? " blended" : "");
    std::snprintf(object, sizeof object, "vs %.8s fs %.8s %llx+%u", vs->hash.c_str(), fs ? fs->hash.c_str() : "-", (unsigned long long)address, count);
    p_vkCmdBeginQuery(cb, s.pool, uint32_t(s.draws.size()), vk_features().occlusionQueryPrecise ? VK_QUERY_CONTROL_PRECISE_BIT : 0);
    s.draws.push_back({pass, object, uint64_t(count) / 3 * instances});
    return int32_t(s.draws.size() - 1);
}

void hidden_end_draw(VkCommandBuffer cb, int32_t query) {
    if (query >= 0) p_vkCmdEndQuery(cb, g_samples[g_now].pool, uint32_t(query));
}

}  // namespace nx::nvn
