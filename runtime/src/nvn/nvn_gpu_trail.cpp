// Where the GPU was when it hung. A lost device says nothing about the draw that did it, and a hang deep in a game on
// a player's phone cannot be bisected from here. So every render pass and dispatch of the submits in flight is marked
// with a timestamp at its start and its draws are remembered; when the device is lost (gpu_hung, nvn_vk.cpp), the
// marks the GPU reached are read back and the log gets the first one it did not, with its shaders, and the shaders
// that were new in the last seconds (the usual suspects when a scene starts), which need nothing from the GPU. With
// VK_EXT_device_fault, also what the driver says. NX_HANG_DIAGNOSIS=1 or 2; the performance tests
// turn it on for the passes' times.
// The performance test (nvn_perf_test.cpp) reads the same marks when a submit is done, to tell which passes the GPU
// spends the frame on at the game's real load.
#include <algorithm>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "nvn_frame_rows.h"
#include "nvn_live_settings.h"
#include "nvn_shaders.h"
#include "nvn_vk.h"
#include "platform.h"

namespace nx::nvn {

using namespace nx::vk;

namespace {

constexpr uint32_t kSlots = 8, kMarks = 1024;
constexpr int kSteps = 8;
constexpr double kLate = 15;  // milliseconds of the GPU: with what else a frame needs, 60 fps do not hold

using Draw = TrailDraw;
struct Mark {
    std::string text;
    size_t first_draw;
    TrailPass pass{};  // width 0: `text` says it
    std::string what() const {
        if (!pass.width) return text;
        char b[96];
        std::snprintf(b, sizeof b, "pass %ux%u, %u colours (format %d), depth format %d", pass.width, pass.height, pass.colours, pass.format, pass.depth);
        return b;
    }
};
struct Trail {
    VkQueryPool pool = VK_NULL_HANDLE;
    uint64_t order = 0, frame = 0;  // order 0: never used
    bool timed = false;             // for the performance test
    bool trimmed = false;  // begun with NX_PASS_TRIM
    int step = 0;          // perf_timed_step
    std::vector<Mark> marks;
    std::vector<Draw> draws;
};
std::mutex g_loops_lock;
std::unordered_map<const ShaderInfo*, uint32_t> g_loops;  // shader -> its loops
Trail g_trails[kSlots];
Trail* g_now = nullptr;
uint64_t g_order = 0;
struct Pair {
    const ShaderInfo *vs, *fs;
    bool operator==(const Pair& o) const { return vs == o.vs && fs == o.fs; }
};
struct PairHash {
    size_t operator()(const Pair& p) const { return size_t(p.vs) * 31 ^ size_t(p.fs); }
};
std::unordered_map<Pair, uint64_t, PairHash> g_first_seen;  // -> frame
VkDevice g_fault_device = VK_NULL_HANDLE;
PFN_vkGetDeviceFaultInfoEXT g_fault_info = nullptr;

bool trail_on() {
    return perf_test_on() || perf_time_passes() || live(Live::HangDiagnosis) > 0;
}

std::string name(const ShaderInfo* s) {
    if (!s) return "-";
    std::lock_guard lk(g_loops_lock);
    auto l = g_loops.find(s);
    return s->hash + (l == g_loops.end() ? "" : "(" + std::to_string(l->second) + " loops)");
}
std::string name(const Draw& d) { return name(d.vs) + " " + name(d.fs); }

void log_mark(const Trail& t, size_t k, bool each) {
    const size_t from = t.marks[k].first_draw, to = k + 1 < t.marks.size() ? t.marks[k + 1].first_draw : t.draws.size();
    log("gpu trail:   mark %zu: %s, %zu draws", k, t.marks[k].what().c_str(), to - from);
    std::vector<std::pair<std::string, uint32_t>> seen;  // the pass's shaders, with how many draws
    uint32_t most = 0, most_instances = 0;
    for (size_t i = from; i < to; i++) {
        const std::string n = name(t.draws[i]);
        auto it = std::find_if(seen.begin(), seen.end(), [&](const auto& s) { return s.first == n; });
        if (it == seen.end()) seen.emplace_back(n, 1);
        else it->second++;
        most = std::max(most, t.draws[i].count), most_instances = std::max(most_instances, t.draws[i].instances);
    }
    if (to > from) log("gpu trail:     most indices %u, most instances %u", most, most_instances);
    for (size_t i = 0; i < seen.size() && i < 60; i++) log("gpu trail:     vs fs %s x%u", seen[i].first.c_str(), seen[i].second);
    if (!each) return;
    for (size_t i = from; i < to && i < from + 130; i++) {
        const Draw& d = t.draws[i];
        log("gpu trail:     draw %zu: %s, topology %u, %u %s x%u%s%s", i, name(d).c_str(), d.topology, d.count,
            d.index_bytes == 0 ? "vertices" : d.index_bytes == 4 ? "indices of 32 bits" : d.index_bytes == 2 ? "indices of 16 bits" : "indices of 8 bits",
            d.instances, d.restart ? ", restart" : "", d.blend ? ", blended" : "");
    }
}

void log_fault() {
    if (!g_fault_info) return log("gpu trail: no VK_EXT_device_fault");
    VkDeviceFaultCountsEXT counts{VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT};
    VkResult r = g_fault_info(g_fault_device, &counts, nullptr);
    log("gpu trail: device fault: %d, %u addresses, %u vendor records", int(r), counts.addressInfoCount, counts.vendorInfoCount);
    if (r < 0) return;
    counts.addressInfoCount = std::min(counts.addressInfoCount, 32u), counts.vendorInfoCount = std::min(counts.vendorInfoCount, 32u);
    counts.vendorBinarySize = 0;
    std::vector<VkDeviceFaultAddressInfoEXT> addresses(counts.addressInfoCount + 1);
    std::vector<VkDeviceFaultVendorInfoEXT> vendor(counts.vendorInfoCount + 1);
    VkDeviceFaultInfoEXT info{VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT};
    info.pAddressInfos = addresses.data(), info.pVendorInfos = vendor.data();
    if (g_fault_info(g_fault_device, &counts, &info) < 0) return;
    log("gpu trail: %.*s", int(sizeof info.description), info.description);
    for (uint32_t k = 0; k < counts.addressInfoCount; k++)
        log("gpu trail:   address type %d at %llx, precision %llx", int(addresses[k].addressType),
            (unsigned long long)addresses[k].reportedAddress, (unsigned long long)addresses[k].addressPrecision);
    for (uint32_t k = 0; k < counts.vendorInfoCount; k++)
        log("gpu trail:   vendor %.*s: %llx %llx", int(sizeof vendor[k].description), vendor[k].description,
            (unsigned long long)vendor[k].vendorFaultCode, (unsigned long long)vendor[k].vendorFaultData);
}

}  // namespace

void gpu_trail_device(VkDevice device, PFN_vkGetDeviceFaultInfoEXT fault_info) { g_fault_device = device, g_fault_info = fault_info; }

void gpu_trail_begin(uint32_t slot, VkCommandBuffer cb) {
    g_now = nullptr;
    if (!trail_on() || slot >= kSlots) return;
    Trail& t = g_trails[slot];
    if (perf_trail_off()) return void(t.timed = false);
    uint32_t used = uint32_t(t.marks.size());  // the others are reset since the last time
    if (!t.pool) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qi.queryCount = kMarks;
        if (p_vkCreateQueryPool(vk_device(), &qi, nullptr, &t.pool) != VK_SUCCESS) return;
        used = kMarks;
    }
    if (used) p_vkCmdResetQueryPool(cb, t.pool, 0, used);
    t.order = ++g_order, t.frame = g_frame.load();
    t.marks.clear(), t.draws.clear();
    t.timed = perf_time_passes(), t.trimmed = perf_pass_trim(), t.step = std::clamp(perf_timed_step(), 0, kSteps - 1);
    g_now = &t;
    gpu_trail_mark(cb, "start");
}

void gpu_trail_mark(VkCommandBuffer cb, const std::string& what) {
    if (!g_now || g_now->marks.size() >= kMarks) return;
    p_vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, g_now->pool, uint32_t(g_now->marks.size()));
    g_now->marks.push_back({what, g_now->draws.size()});
}

void gpu_trail_mark(VkCommandBuffer cb, const TrailPass& pass) {
    if (!g_now || g_now->marks.size() >= kMarks) return;
    p_vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, g_now->pool, uint32_t(g_now->marks.size()));
    g_now->marks.push_back({{}, g_now->draws.size(), pass});
}

bool gpu_trail_active() { return g_now != nullptr; }
bool gpu_trail_timed() { return g_now && g_now->timed; }

void gpu_trail_draw(const TrailDraw& d) {
    if (!g_now) return;
    g_now->draws.push_back(d);
    static Pair known[256];  // most draws use a pair seen before
    const Pair p{d.vs, d.fs};
    Pair& k = known[(size_t(p.vs) >> 4 ^ size_t(p.fs) >> 6) & 255];
    if (!(k == p)) k = p, g_first_seen.try_emplace(p, g_frame.load());
}

// NieR's G-buffer pass (four colour targets) holds ~100 draws of ten materials, and it is where the Adreno 740 hangs:
// it is ended when the shaders change, at least four draws apart. Only with NX_HANG_DIAGNOSIS=2 (each part stores and
// loads the targets again: ~84 more passes per frame in a busy scene).
bool gpu_trail_split(const ShaderInfo* vs, const ShaderInfo* fs, uint32_t color_count) {
    if (!perf_trail_split() || !g_now || color_count < 4 || g_now->draws.empty() || g_now->marks.size() + 64 > kMarks) return false;
    const Draw& last = g_now->draws.back();
    return (last.vs != vs || last.fs != fs) && g_now->draws.size() - g_now->marks.back().first_draw >= 4;
}

void gpu_trail_loops(const ShaderInfo* s, uint32_t loops) {
    std::lock_guard lk(g_loops_lock);
    g_loops[s] = loops;
}

namespace {
struct PassTime {
    uint64_t ticks = 0, passes = 0, draws = 0;
};
struct Times {
    std::map<std::string, PassTime> passes;  // by the pass's size and formats and its most used fragment shader
    uint64_t frames = 0;
} g_times[kSteps][2];  // without and with NX_PASS_TRIM
}  // namespace

void gpu_trail_retired(uint32_t slot) {
    if (slot >= kSlots || !g_trails[slot].timed) return;
    Trail& t = g_trails[slot];
    t.timed = false;
    if (t.marks.size() < 2 || t.draws.size() < (perf_test_on() ? 600 : 200)) return;  // as in the test's averages: busy frames only, in the general one all of play
    std::vector<uint64_t> r(t.marks.size());
    if (p_vkGetQueryPoolResults(vk_device(), t.pool, 0, uint32_t(r.size()), r.size() * 8, r.data(), 8,
                                VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
        return;
    static const double ms = [] {
        VkPhysicalDeviceProperties props{};
        p_vkGetPhysicalDeviceProperties(vk_physical(), &props);
        return props.limits.timestampPeriod / 1e6;
    }();
    // The general test keeps the frames that the GPU was late with apart, as step 1.
    const bool general = live(Live::Test) == 4, late = general && r.back() > r.front() && double(r.back() - r.front()) * ms > kLate;
    RowPasses row;
    Times& times = g_times[general ? int(late) : t.step][t.trimmed];
    times.frames++;
    for (size_t k = 0; k + 1 < t.marks.size(); k++) {
        const size_t from = t.marks[k].first_draw, to = t.marks[k + 1].first_draw;
        std::unordered_map<const ShaderInfo*, uint32_t> uses;
        const ShaderInfo* most = nullptr;
        for (size_t i = from; i < to; i++)
            if (const ShaderInfo* fs = t.draws[i].fs; ++uses[fs] > (most ? uses[most] : 0)) most = fs;
        const TrailPass& pass = t.marks[k].pass;
        (!pass.width ? row.outside : pass.width == pass.height && pass.width >= 512 ? row.shadow : !pass.depth ? row.effects
         : pass.format == VK_FORMAT_R32_SFLOAT || !pass.colours ? row.depth : row.scene) += float(r[k + 1] > r[k] ? double(r[k + 1] - r[k]) * ms : 0);
        PassTime& p = times.passes[t.marks[k].what() + (most ? ", fs " + most->hash : "")];
        p.ticks += r[k + 1] > r[k] ? r[k + 1] - r[k] : 0, p.passes++, p.draws += to - from;
    }
    rows_passes(row);
}

void gpu_trail_clear_times() {
    for (auto& step : g_times)
        for (Times& t : step) t = {};
}

void gpu_trail_log_times(int step, const char* name) {
    if (step >= kSteps) return;
    VkPhysicalDeviceProperties props{};
    p_vkGetPhysicalDeviceProperties(vk_physical(), &props);
    for (int trimmed = 0; trimmed < 2; trimmed++) {
        const Times& times = g_times[step][trimmed];
        if (!times.frames) continue;
        const double n = double(times.frames), ms = props.limits.timestampPeriod / 1e6 / n;
        std::vector<std::pair<std::string, PassTime>> v(times.passes.begin(), times.passes.end());
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second.ticks > b.second.ticks; });
        double all = 0;
        for (const auto& p : v) all += double(p.second.ticks) * ms;
        double passes = 0;
        for (const auto& p : v) passes += double(p.second.passes) / n;
        log("perf passes: %.2f ms of GPU per frame over %llu busy frames, %.0f parts%s%s%s", all, (unsigned long long)times.frames, passes,
            trimmed ? ", unused targets skipped" : "", name ? ", step " : "", name ? name : "");
        for (size_t k = 0; k < v.size() && k < 40; k++)
            log("perf passes:   %6.3f ms  %s (per frame: %.1f passes, %.0f draws)", double(v[k].second.ticks) * ms,
                v[k].first.c_str(), double(v[k].second.passes) / n, double(v[k].second.draws) / n);
    }
}

void gpu_trail_report() {
    static std::once_flag once;
    std::call_once(once, [] {
        if (!trail_on()) return log("gpu trail: NX_HANG_DIAGNOSIS is off, so where the GPU stopped is not known"), log_fault();
        const uint64_t frame = g_frame.load();
        for (const auto& [p, seen] : g_first_seen)
            if (seen + 300 > frame) log("gpu trail: new since frame %llu (now %llu): vs fs %s", (unsigned long long)seen,
                                        (unsigned long long)frame, name({p.vs, p.fs, 0, 0, 0, 0, 0, 0}).c_str());
        std::vector<const Trail*> order;
        for (const Trail& t : g_trails)
            if (t.order) order.push_back(&t);
        std::sort(order.begin(), order.end(), [](const Trail* a, const Trail* b) { return a->order < b->order; });
        // A pool whose reset the GPU never reached still holds the marks of an older submit: only times that go on
        // from the ones before count.
        uint64_t latest = 0;
        bool found = false;
        for (const Trail* t : order) {
            std::vector<uint64_t> r(2 * t->marks.size());
            VkResult res = p_vkGetQueryPoolResults(vk_device(), t->pool, 0, uint32_t(t->marks.size()), r.size() * 8, r.data(), 16,
                                                   VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
            size_t done = 0;
            while (done < t->marks.size() && r[2 * done + 1] && r[2 * done] >= latest) latest = r[2 * done++];
            log("gpu trail: submit %llu, frame %llu: %zu of %zu marks reached (%d)", (unsigned long long)t->order,
                (unsigned long long)t->frame, done, t->marks.size(), int(res));
            if (done == t->marks.size() || found) continue;
            found = true;  // the pass that began at the last mark reached did not end
            for (size_t k = done > 2 ? done - 2 : 0; k < std::min(done + 2, t->marks.size()); k++) {
                if (k + 1 == done) log("gpu trail:   THE GPU STOPPED HERE:");
                log_mark(*t, k, k + 1 == done);
            }
        }
        log_fault();
    });
}

}  // namespace nx::nvn
