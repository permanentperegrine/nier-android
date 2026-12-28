// "Skip hidden objects" (nvn_skip_hidden.cpp) as it is, in a made-up city: houses on a grid with small things between them, and a
// camera that runs through and turns. Occlusion queries are counted in a small software depth buffer and known three submits
// later. Compares NX_SHOW_LESS=0 and 1 on the same way: how much is drawn, and how much of the picture is missing because
// something visible was left out. Where an object is on the screen is known for none of them, as for most that show up in play.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "nvn.h"
#include "nvn_frame_rows.h"
#include "nvn_skip_hidden.h"
#include "nvn_vk.h"

using namespace nx::nvn;

namespace {
int g_skip = 0;
bool g_less = false;
uint64_t g_serial = 0, g_done = 0;

struct Pool {
    std::vector<uint64_t> pixels = std::vector<uint64_t>(4096);
};
Pool* g_pool = nullptr;
uint32_t g_query = 0;
uint64_t g_pixels = 0;
bool g_counting = false;

VKAPI_ATTR VkResult VKAPI_CALL create_pool(VkDevice, const VkQueryPoolCreateInfo*, const VkAllocationCallbacks*, VkQueryPool* out) {
    *out = VkQueryPool(new Pool);
    return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL reset_pool(VkCommandBuffer, VkQueryPool, uint32_t, uint32_t) {}
VKAPI_ATTR void VKAPI_CALL begin_query(VkCommandBuffer, VkQueryPool p, uint32_t q, VkQueryControlFlags) {
    g_pool = reinterpret_cast<Pool*>(p), g_query = q, g_pixels = 0, g_counting = true;
}
VKAPI_ATTR void VKAPI_CALL end_query(VkCommandBuffer, VkQueryPool, uint32_t) { g_pool->pixels[g_query] = g_pixels, g_counting = false; }
VKAPI_ATTR VkResult VKAPI_CALL results(VkDevice, VkQueryPool p, uint32_t, uint32_t n, size_t, void* out, VkDeviceSize, VkQueryResultFlags) {
    std::memcpy(out, reinterpret_cast<Pool*>(p)->pixels.data(), n * 8);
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
bool perf_show_less() { return g_less; }
void rows_hidden(const RowHidden&) {}
int perf_skip_hidden() { return g_skip; }
uint64_t frame_completed() { return g_done; }
bool is_turnip() { return true; }
bool render_pass_objects() { return false; }
VkDevice vk_device() { return nullptr; }
}

namespace {
constexpr int W = 224, H = 126, kFrames = 1500, kLate = 3;
constexpr float kGrid = 28;

struct Object {
    float at[3], half[3];
    uint64_t place;
};
struct Result {
    double drawn = 0, missing = 0;  // draws a frame; percent of the picture
    int busiest = 0;                // draws in the frame that 1% are above
};

Result run(uint32_t seed, bool less) {
    std::mt19937 rng(seed);
    const auto pick = [&](float a, float b) { return a + (b - a) * float(rng()) / 4294967296.0f; };
    std::vector<Object> objects;
    const auto add = [&](float x, float z, float hx, float hy, float hz) {
        objects.push_back({{x, hy, z}, {hx, hy, hz}, (objects.size() + 1) * 0x9E3779B97F4A7C15ull | 1});
    };
    for (int x = -6; x <= 6; x++)
        for (int z = -6; z <= 6; z++) {
            const float cx = float(x) * kGrid, cz = float(z) * kGrid;
            if (pick(0, 1) < 0.65f) {
                const float dx = pick(-3, 3), dz = pick(-3, 3), hx = pick(5, 10), hy = pick(4, 25), hz = pick(5, 10);
                add(cx + dx, cz + dz, hx, hy, hz);
            }
            for (int k = 0; k < 20; k++) {
                const float dx = pick(-14, 14), dz = pick(-14, 14), hx = pick(0.2f, 1.5f), hy = pick(0.2f, 1.5f), hz = pick(0.2f, 1.5f);
                add(cx + dx, cz + dz, hx, hy, hz);
            }
        }
    const auto blocked = [&](float x, float z) {
        return std::any_of(objects.begin(), objects.end(), [&](const Object& o) {
            return std::fabs(x - o.at[0]) < o.half[0] + 0.7f && std::fabs(z - o.at[2]) < o.half[2] + 0.7f;
        });
    };
    g_less = less, g_skip = 0;
    skip_begin_submit(VK_NULL_HANDLE, ++g_serial);  // starts from nothing
    g_skip = 1;

    float eye[3] = {14, 2, 14}, yaw = 0, turning = 0, wanted = 0;
    int until = 0;
    std::vector<float> depth(W * H), truth(W * H);
    std::vector<int> front(W * H);
    std::vector<char> drawn(objects.size());
    std::vector<int> draws;
    Result out;
    for (int f = 0; f < kFrames; f++) {
        if (--until <= 0) until = int(pick(20, 120)), wanted = pick(0, 1) < 0.45f ? 0 : pick(-1.5f, 1.5f);
        turning += (wanted - turning) * 0.15f, yaw += turning / 60;
        const float x = eye[0] + std::sin(yaw) * 9 / 60, z = eye[2] + std::cos(yaw) * 9 / 60;
        if (!blocked(x, z) && std::fabs(x) < 120 && std::fabs(z) < 120) eye[0] = x, eye[2] = z;
        else yaw += 0.05f;
        const float s = std::sin(yaw), c = std::cos(yaw), zoom = 1.7f, across = zoom * H / W;
        const float block[32] = {c, 0, -s, -(c * eye[0] - s * eye[2]), 0, 1, 0, -eye[1], -s, 0, -c, s * eye[0] + c * eye[2], 0, 0, 0, 1,
                                 across, 0, 0, 0, 0, zoom, 0, 0, 0, 0, -1.0002f, -0.2f, 0, 0, -1, 0};
        const View view(block);
        std::vector<std::pair<float, int>> order;  // the nearest first
        for (size_t k = 0; k < objects.size(); k++) {
            const float dx = objects[k].at[0] - eye[0], dz = objects[k].at[2] - eye[2], d = dx * dx + dz * dz;
            if (d < 160 * 160) order.push_back({d, int(k)});
        }
        std::sort(order.begin(), order.end());
        std::fill(depth.begin(), depth.end(), 1e9f), std::fill(truth.begin(), truth.end(), 1e9f), std::fill(front.begin(), front.end(), -1);
        g_done = ++g_serial - kLate;
        skip_begin_submit(VK_NULL_HANDLE, g_serial);
        int n = 0;
        std::vector<int> inside;  // the game leaves out what is outside the view
        const auto draw = [&](int k, SkipPass pass) {
            SkipDraw d;
            d.pass = pass, d.indices = 0x1000 + uint64_t(k), d.count = 36, d.place = objects[size_t(k)].place, d.shader = &objects;
            return d;
        };
        for (const auto& [distance, k] : order) {
            const Object& o = objects[size_t(k)];
            const float world[16] = {1, 0, 0, o.at[0], 0, 1, 0, o.at[1], 0, 0, 1, o.at[2], 0, 0, 0, 1};
            const Bounds box{{-o.half[0], -o.half[1], -o.half[2]}, {o.half[0], o.half[1], o.half[2]}};
            const Seen seen = look_at(view, box, world, 1);
            if (seen.outside) continue;
            inside.push_back(k);
            SkipDraw d = draw(k, SkipPass::Depth);
            const bool left_out = skip_draw(d);
            const int32_t query = left_out ? -1 : skip_test_begin(VK_NULL_HANDLE);
            const bool writes = !left_out && !skip_unseen();
            drawn[size_t(k)] = writes, n += !left_out;
            int x0 = 0, x1 = W, y0 = 0, y1 = H;
            if (!seen.behind) {
                x0 = std::max(0, int((seen.edge[0] * 0.5f + 0.5f) * W) - 1), x1 = std::min(W, int((seen.edge[1] * 0.5f + 0.5f) * W) + 2);
                y0 = std::max(0, int((seen.edge[2] * 0.5f + 0.5f) * H) - 1), y1 = std::min(H, int((seen.edge[3] * 0.5f + 0.5f) * H) + 2);
            }
            for (int py = y0; py < y1; py++)
                for (int px = x0; px < x1; px++) {
                    const float u = ((float(px) + 0.5f) / W * 2 - 1) / across, v = ((float(py) + 0.5f) / H * 2 - 1) / zoom;
                    const float ray[3] = {c * u + s, v, -s * u + c};
                    float in = 0.1f, away = 1e9f;
                    for (int a = 0; a < 3; a++) {
                        const float slow = std::fabs(ray[a]) < 1e-6f ? 1e-6f : ray[a];
                        const float t0 = (o.at[a] - o.half[a] - eye[a]) / slow, t1 = (o.at[a] + o.half[a] - eye[a]) / slow;
                        in = std::max(in, std::min(t0, t1)), away = std::min(away, std::max(t0, t1));
                    }
                    const size_t at = size_t(py * W + px);
                    if (in > away) continue;
                    if (in < truth[at]) truth[at] = in, front[at] = k;
                    if (left_out || in >= depth[at]) continue;
                    g_pixels += g_counting;
                    if (writes) depth[at] = in;
                }
            skip_test_end(VK_NULL_HANDLE, query);
        }
        int holes = 0;
        for (int k : inside) n += !skip_draw(draw(k, SkipPass::Scene));
        for (int k : front) holes += k >= 0 && !drawn[size_t(k)];
        if (f < 100) continue;
        out.drawn += n, out.missing += 100.0 * holes / (W * H), draws.push_back(n);
    }
    std::sort(draws.begin(), draws.end());
    out.drawn /= double(draws.size()), out.missing /= double(draws.size()), out.busiest = draws[draws.size() * 99 / 100];
    return out;
}
}  // namespace

int main() {
    int failed = 0;
    Result all, less;
    for (uint32_t seed : {1u, 2u, 5u}) {
        const Result a = run(seed, false), b = run(seed, true);
        std::printf("city %u: everything %.0f draws, 1%% above %d, %.4f%% missing | less %.0f, %d, %.4f%%\n", seed, a.drawn, a.busiest, a.missing, b.drawn,
                    b.busiest, b.missing);
        all.drawn += a.drawn, all.missing += a.missing, all.busiest += a.busiest;
        less.drawn += b.drawn, less.missing += b.missing, less.busiest += b.busiest;
    }
    const auto check = [&](const char* what, bool ok) { std::printf("%s: %s\n", ok ? "ok" : "FAIL", what), failed += !ok; };
    check("less is drawn", less.drawn < all.drawn);
    check("a tenth less in the busiest frames", less.busiest < all.busiest * 0.9);
    check("little more is missing", less.missing < all.missing * 1.4);
    return failed != 0;
}
