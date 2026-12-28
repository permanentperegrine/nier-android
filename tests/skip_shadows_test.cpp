// "Skip hidden objects" in shadow maps (nvn_skip_hidden.cpp): what leaves no texel is left out, with NX_SKIP_HIDDEN=3 also what
// leaves next to nothing in the far part, and what shows up again is drawn again soon. Results are known three submits later.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "nvn.h"
#include "nvn_skip_hidden.h"
#include "nvn_vk.h"

using namespace nx::nvn;

namespace {
int g_skip = 0;
uint64_t g_serial = 0, g_done = 0, g_texels = 0;

using Pool = std::vector<uint64_t>;
VKAPI_ATTR VkResult VKAPI_CALL create_pool(VkDevice, const VkQueryPoolCreateInfo*, const VkAllocationCallbacks*, VkQueryPool* out) {
    *out = VkQueryPool(new Pool(4096));
    return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL reset_pool(VkCommandBuffer, VkQueryPool, uint32_t, uint32_t) {}
VKAPI_ATTR void VKAPI_CALL begin_query(VkCommandBuffer, VkQueryPool p, uint32_t q, VkQueryControlFlags) { (*reinterpret_cast<Pool*>(p))[q] = g_texels; }
VKAPI_ATTR void VKAPI_CALL end_query(VkCommandBuffer, VkQueryPool, uint32_t) {}
VKAPI_ATTR VkResult VKAPI_CALL results(VkDevice, VkQueryPool p, uint32_t, uint32_t n, size_t, void* out, VkDeviceSize, VkQueryResultFlags) {
    std::memcpy(out, reinterpret_cast<Pool*>(p)->data(), n * 8);
    return VK_SUCCESS;
}
}  // namespace

namespace nx {
void log(const char*, ...) {}
}
namespace nx::vk {
PFN_vkCreateQueryPool p_vkCreateQueryPool = create_pool;
PFN_vkCmdResetQueryPool p_vkCmdResetQueryPool = reset_pool;
PFN_vkCmdBeginQuery p_vkCmdBeginQuery = begin_query;
PFN_vkCmdEndQuery p_vkCmdEndQuery = end_query;
PFN_vkGetQueryPoolResults p_vkGetQueryPoolResults = results;
}
namespace nx::nvn {
int perf_skip_hidden() { return g_skip; }
uint64_t frame_completed() { return g_done; }
bool is_turnip() { return true; }
bool render_pass_objects() { return false; }
VkDevice vk_device() { return nullptr; }
const VkPhysicalDeviceFeatures& vk_features() {
    static const VkPhysicalDeviceFeatures f{};
    return f;
}
}

namespace {
constexpr int kLate = 3, kObjects = 200;

void check(bool ok, const char* what, int k, int f) {
    if (ok) return;
    std::printf("failed: %s (object %d, submit %d)\n", what, k, f);
    std::exit(1);
}

// One submit; whether each object was drawn so that it can be seen.
std::vector<char> submit(const std::vector<uint64_t>& texels, bool far, int& draws) {
    g_done = ++g_serial > kLate ? g_serial - kLate : 0;
    skip_begin_submit(VK_NULL_HANDLE, g_serial);
    std::vector<char> seen(texels.size());
    draws = 0;
    for (size_t k = 0; k < texels.size(); k++) {
        SkipDraw d;
        d.pass = SkipPass::Shadow, d.indices = 0x1000 + k, d.count = 36, d.place = (k + 1) * 0x9E3779B97F4A7C15ull | 1, d.far = far;
        if (skip_draw(d)) continue;
        draws++;
        seen[k] = !skip_unseen();
        g_texels = texels[k];
        skip_test_end(VK_NULL_HANDLE, skip_test_begin(VK_NULL_HANDLE));
    }
    return seen;
}

void run(int skip, bool far) {
    std::vector<uint64_t> texels(kObjects);
    for (int k = 0; k < kObjects; k++) texels[size_t(k)] = uint64_t(k % 4 == 0 ? 0 : k % 4 == 1 ? 5 : k % 4 == 2 ? 16 : 500);
    g_skip = 0, skip_begin_submit(VK_NULL_HANDLE, ++g_serial);  // starts from nothing
    g_skip = skip;
    const uint64_t enough = skip == 3 && far ? 16 : 1;
    int draws = 0, all = 0;
    for (int f = 0; f < 400; f++) {
        const std::vector<char> seen = submit(texels, far, draws);
        for (int k = 0; k < kObjects; k++) {
            if (texels[size_t(k)] >= enough) check(seen[size_t(k)], "a shadow is missing", k, f);
            else if (f > 45) check(!seen[size_t(k)], "drawn for nothing", k, f);
        }
        if (f >= 200) all += draws;
    }
    const int gone = kObjects / 4 * (enough > 1 ? 2 : 1);
    const double expected = kObjects - gone * (1 - 1.0 / (far ? 8 : 4));
    check(std::abs(all / 200.0 - expected) < 1, "the number of draws", int(all / 200.0), int(expected));
    std::printf("strength %d, %s part: %.1f of %d draws\n", skip, far ? "far" : "near", all / 200.0, kObjects);
    // All of them come into view: each is there again after its next test and the way of its result.
    for (uint64_t& t : texels) t = 100;
    for (int f = 0; f < 60; f++) {
        const std::vector<char> seen = submit(texels, far, draws);
        for (int k = 0; k < kObjects; k++) check(seen[size_t(k)] || f <= (far ? 8 : 4) + kLate, "came back too late", k, f);
    }
}
}  // namespace

int main() {
    run(2, true), run(2, false), run(3, false), run(3, true), run(2, true);
    std::puts("ok");
}
