// Frame generation (nvn_framegen.cpp) on whatever Vulkan device there is (lavapipe will do), without the game:
//   framegen_test <width> <height> <before.rgba> <picture.rgba> <out.rgba> [<before with interface> <picture with interface>] [-p <phase>] [-n <times>]
// Raw RGBA8 pictures. Without arguments: made-up pictures whose middle is known, with the interface over them.
#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "nvn_framegen.h"
#include "nvn_live_settings.h"
#include "nvn_vk.h"

using namespace nx::nvn;

// The entry points that nvn_framegen.cpp and this file call, from the loader itself.
#define ENTRIES(X) X(vkCreateImage) X(vkCreateImageView) X(vkAllocateMemory) X(vkBindImageMemory) X(vkGetImageMemoryRequirements) \
    X(vkCreateSampler) X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkCreateShaderModule) X(vkDestroyShaderModule) \
    X(vkCreateGraphicsPipelines) X(vkCmdPipelineBarrier) X(vkUpdateDescriptorSets) X(vkCmdBeginRendering) X(vkCmdEndRendering) \
    X(vkCmdEndRenderPass) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdPushConstants) X(vkCmdSetViewport) \
    X(vkCmdSetScissor) X(vkCmdDraw) X(vkCreateQueryPool) X(vkGetPhysicalDeviceProperties) X(vkGetQueryPoolResults) \
    X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp)
extern "C" {
#define X(f) VKAPI_ATTR decltype(f) f;
ENTRIES(X)
#undef X
}
namespace nx {
void log(const char* f, ...) {
    va_list a;
    va_start(a, f), std::vprintf(f, a), va_end(a), std::puts("");
}
namespace vk {
#define X(f) PFN_##f p_##f = ::f;
ENTRIES(X)
#undef X
}  // namespace vk
}  // namespace nx

namespace {
VkInstance g_instance;
VkPhysicalDevice g_physical;
VkDevice g_device;
VkQueue g_queue;
VkDescriptorPool g_pool;
VkCommandPool g_commands;
VkBuffer g_buffer;
uint8_t* g_bytes;
uint32_t W, H;
int g_failed = 0;
#define MUST(x) if ((x) != VK_SUCCESS) std::printf("failed: %s\n", #x), std::exit(2)

void start() {
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    ai.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ii{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ii.pApplicationInfo = &ai;
    const char* layer = "VK_LAYER_KHRONOS_validation";
    if (std::getenv("VALIDATE")) ii.enabledLayerCount = 1, ii.ppEnabledLayerNames = &layer;
    if (vkCreateInstance(&ii, nullptr, &g_instance) != VK_SUCCESS) std::puts("no Vulkan here: skipped"), std::exit(77);
    uint32_t n = 1;
    if (vkEnumeratePhysicalDevices(g_instance, &n, &g_physical) < 0 || !n) std::puts("no Vulkan device: skipped"), std::exit(77);
    float one = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueCount = 1, qi.pQueuePriorities = &one;
    VkPhysicalDeviceVulkan13Features f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    f.dynamicRendering = VK_TRUE;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.pNext = &f, di.queueCreateInfoCount = 1, di.pQueueCreateInfos = &qi;
    MUST(vkCreateDevice(g_physical, &di, nullptr, &g_device));
    vkGetDeviceQueue(g_device, 0, 0, &g_queue);
    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    MUST(vkCreateCommandPool(g_device, &ci, nullptr, &g_commands));
    VkDescriptorPoolSize s{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 60000};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 10000, pi.poolSizeCount = 1, pi.pPoolSizes = &s;
    MUST(vkCreateDescriptorPool(g_device, &pi, nullptr, &g_pool));
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = 4096 * 2304 * 4, bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    MUST(vkCreateBuffer(g_device, &bi, nullptr, &g_buffer));
    VkMemoryRequirements r;
    vkGetBufferMemoryRequirements(g_device, g_buffer, &r);
    VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mi.allocationSize = r.size, mi.memoryTypeIndex = memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory m;
    MUST(vkAllocateMemory(g_device, &mi, nullptr, &m));
    MUST(vkBindBufferMemory(g_device, g_buffer, m, 0));
    MUST(vkMapMemory(g_device, m, 0, VK_WHOLE_SIZE, 0, reinterpret_cast<void**>(&g_bytes)));
}

template <class F>
void run(F f) {
    VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = g_commands, ai.commandBufferCount = 1;
    VkCommandBuffer cb;
    MUST(vkAllocateCommandBuffers(g_device, &ai, &cb));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    MUST(vkBeginCommandBuffer(cb, &bi));
    f(cb);
    MUST(vkEndCommandBuffer(cb));
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1, si.pCommandBuffers = &cb;
    MUST(vkQueueSubmit(g_queue, 1, &si, VK_NULL_HANDLE));
    MUST(vkQueueWaitIdle(g_queue));
    vkFreeCommandBuffers(g_device, g_commands, 1, &cb);
}

GpuImage window_texture() {
    GpuImage i;
    i.format = VK_FORMAT_R8G8B8A8_UNORM, i.width = W, i.height = H;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = i.format, ci.extent = {W, H, 1}, ci.mipLevels = ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT, ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    MUST(vkCreateImage(g_device, &ci, nullptr, &i.image));
    VkMemoryRequirements r;
    vkGetImageMemoryRequirements(g_device, i.image, &r);
    VkMemoryAllocateInfo mi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    mi.allocationSize = r.size, mi.memoryTypeIndex = memory_type(r.memoryTypeBits, 0);
    MUST(vkAllocateMemory(g_device, &mi, nullptr, &i.memory));
    MUST(vkBindImageMemory(g_device, i.image, i.memory, 0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = i.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = i.format, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    MUST(vkCreateImageView(g_device, &vi, nullptr, &i.view));
    return i;
}

using Picture = std::vector<uint8_t>;
void fill(GpuImage& i, const Picture& p) {
    std::memcpy(g_bytes, p.data(), p.size());
    run([&](VkCommandBuffer cb) {
        transition(cb, i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {W, H, 1};
        vkCmdCopyBufferToImage(cb, g_buffer, i.image, i.layout, 1, &c);
    });
}
Picture read(GpuImage& i) {
    run([&](VkCommandBuffer cb) {
        transition(cb, i, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, c.imageExtent = {W, H, 1};
        vkCmdCopyImageToBuffer(cb, i.image, i.layout, g_buffer, 1, &c);
    });
    return Picture(g_bytes, g_bytes + size_t(W) * H * 4);
}

// As a frame goes: the scene, then the interface over it, then it is shown.
Picture between(const Picture scenes[2], const Picture done[2], float phase, int times) {
    static GpuImage window[2] = {window_texture(), window_texture()};
    framegen_forget();
    Picture out;
    for (int k = 0; k < 2; k++) {
        fill(window[k], scenes[k]);
        run([&](VkCommandBuffer cb) { framegen_scene(cb, window[k]); });
        fill(window[k], done[k]);
        uint64_t before = 0;
        const bool ready = framegen_ready(window[k], &before);
        if (ready != (k == 1) || (ready && before != 1)) std::printf("FAILED: framegen_ready\n"), g_failed++;
        run([&](VkCommandBuffer cb) { framegen_keep(cb, window[k], uint64_t(k + 1)); });
    }
    GpuImage* made = nullptr;
    for (int k = 0; k < times; k++) run([&](VkCommandBuffer cb) {
        framegen_clock_begin(cb);
        made = framegen_between(cb, window[0], window[1], phase);
        framegen_clock_end(cb);
    });
    if (!made) return std::printf("FAILED: no picture\n"), g_failed++, scenes[0];
    return read(*made);
}

Picture load(const char* f) {
    Picture p(size_t(W) * H * 4);
    FILE* in = std::fopen(f, "rb");
    if (!in || std::fread(p.data(), 1, p.size(), in) != p.size()) std::printf("cannot read %s\n", f), std::exit(2);
    std::fclose(in);
    return p;
}

double psnr(const Picture& a, const Picture& b) {
    double sum = 0;
    for (size_t k = 0; k < a.size(); k++)
        if (k % 4 != 3) sum += double(a[k] - b[k]) * (a[k] - b[k]);
    return 10 * std::log10(255.0 * 255.0 / std::max(sum / (double(a.size()) * 3 / 4), 1e-9));
}
void check(bool ok, const char* what, double value) {
    std::printf("%s: %s (%.1f)\n", ok ? "ok" : "FAILED", what, value);
    g_failed += !ok;
}

// Smooth random stuff, everywhere different.
float noise(float x, float y, int seed) {
    auto at = [&](int i, int j) {
        uint32_t h = uint32_t(i) * 374761393u + uint32_t(j) * 668265263u + uint32_t(seed) * 2147483647u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return float((h ^ (h >> 16)) & 1023) / 1023.0f;
    };
    const float fx = std::floor(x), fy = std::floor(y);
    float u = x - fx, v = y - fy;
    u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
    const int i = int(fx), j = int(fy);
    return (at(i, j) * (1 - u) + at(i + 1, j) * u) * (1 - v) + (at(i, j + 1) * (1 - u) + at(i + 1, j + 1) * u) * v;
}
// At time t: a wall that goes by, as when the camera turns, and in front of it a disc that goes the other way.
Picture made_up(float t, float speed) {
    Picture p(size_t(W) * H * 4, 255);
    const float cx = W * 0.5f - 24 * t, cy = H * 0.5f + 10 * t;
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            const float dx = x - cx, dy = y - cy;
            const bool disc = dx * dx + dy * dy < 150 * 150;
            const float u = disc ? dx + 900 : x - speed * t, v = disc ? dy + 900 : y - speed * 0.25f * t;
            const int s = disc ? 7 : 1;
            const float n = 0.5f * noise(u / 41, v / 41, s) + 0.3f * noise(u / 13, v / 13, s + 1) + 0.2f * noise(u / 5, v / 5, s + 2);
            uint8_t* o = &p[(size_t(y) * W + x) * 4];
            o[0] = uint8_t(255 * n), o[1] = uint8_t(230 * n), o[2] = uint8_t(disc ? 120 : 190 * n);
        }
    return p;
}
}  // namespace

namespace nx::nvn {
VkDevice vk_device() { return g_device; }
VkPhysicalDevice vk_physical() { return g_physical; }
int live(Live) { return 1; }
bool render_pass_objects() { return false; }
VkRenderPass compatible_render_pass(uint32_t, const VkFormat*, VkFormat) { return VK_NULL_HANDLE; }
void begin_render_pass(VkCommandBuffer, uint32_t, const VkFormat*, const VkRenderingAttachmentInfo*, VkFormat,
                       const VkRenderingAttachmentInfo&, const VkRenderingAttachmentInfo&, VkExtent2D) {}
void pass_mark_written(uint32_t) {}
uint32_t memory_type(uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties m;
    vkGetPhysicalDeviceMemoryProperties(g_physical, &m);
    for (uint32_t k = 0; k < m.memoryTypeCount; k++)
        if ((bits >> k & 1) && (m.memoryTypes[k].propertyFlags & want) == want) return k;
    return 0;
}
VkDescriptorSet descriptor_set(VkDescriptorSetLayout layout) {
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = g_pool, ai.descriptorSetCount = 1, ai.pSetLayouts = &layout;
    VkDescriptorSet s;
    MUST(vkAllocateDescriptorSets(g_device, &ai, &s));
    return s;
}
void transition(VkCommandBuffer cb, GpuImage& i, VkImageLayout to) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = i.layout, b.newLayout = to, b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = i.image, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    i.layout = to;
}
}  // namespace nx::nvn

int main(int argc, char** argv) {
    std::vector<const char*> files;
    float phase = 0.5f;
    int times = 1;
    for (int k = 1; k < argc; k++) {
        if (!std::strcmp(argv[k], "-p")) phase = float(std::atof(argv[++k]));
        else if (!std::strcmp(argv[k], "-n")) times = std::atoi(argv[++k]);
        else files.push_back(argv[k]);
    }
    W = files.size() > 1 ? std::atoi(files[0]) : 1280, H = files.size() > 1 ? std::atoi(files[1]) : 720;
    start();
    if (!framegen_on()) return 1;
    if (files.size() >= 5) {
        const Picture scenes[2] = {load(files[2]), load(files[3])};
        const Picture done[2] = {files.size() >= 7 ? load(files[5]) : scenes[0], files.size() >= 7 ? load(files[6]) : scenes[1]};
        const Picture out = between(scenes, done, phase, times);
        FILE* f = std::fopen(files[4], "wb");
        std::fwrite(out.data(), 1, out.size(), f), std::fclose(f);
        const FramegenTimes t = framegen_take_times();
        std::printf("%.1f ms for the movement, %.1f for the picture on this device\n", t.moves, t.draw);
        return g_failed;
    }
    for (float speed : {0.0f, 6.0f, 37.0f, 60.0f}) {
        const Picture scenes[2] = {made_up(0, speed), made_up(1, speed)};
        const double got = psnr(between(scenes, scenes, 0.5f, 1), made_up(0.5f, speed));
        char what[80];
        std::snprintf(what, sizeof what, "%.0f pixels a frame, dB from the true middle", double(speed));
        check(got > 27, what, got);
        const double third = psnr(between(scenes, scenes, 1 / 3.0f, 1), made_up(1 / 3.0f, speed));
        check(third > 27, "the same a third of the way", third);
    }
    // The interface: a bar with "text" that stays, and a box that is only in the second picture.
    const Picture scenes[2] = {made_up(0, 37), made_up(1, 37)};
    Picture done[2] = {scenes[0], scenes[1]};
    auto on_bar = [&](uint32_t x, uint32_t y) { return x >= 100 && x < 500 && y >= 60 && y < 90; };
    auto on_box = [&](uint32_t x, uint32_t y) { return x >= 900 && x < 1100 && y >= 500 && y < 620; };
    for (int k = 0; k < 2; k++)
        for (uint32_t y = 0; y < H; y++)
            for (uint32_t x = 0; x < W; x++)
                for (int c = 0; c < 3; c++) {
                    uint8_t& o = done[k][(size_t(y) * W + x) * 4 + c];
                    if (on_bar(x, y) && (x / 3 + y / 5) % 3 == 0) o = 235;
                    if (k && on_box(x, y)) o = uint8_t(o / 2 + 40);
                }
    const Picture out = between(scenes, done, 0.5f, 1);
    int moved = 0, spread = 0;
    const Picture truth = made_up(0.5f, 37);
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++)
            for (int c = 0; c < 3; c++) {
                const size_t k = (size_t(y) * W + x) * 4 + c;
                if (on_box(x, y) || (on_bar(x, y) && (x / 3 + y / 5) % 3 == 0)) moved = std::max(moved, std::abs(out[k] - done[1][k]));
                else if (x > 90 && x < 510 && y > 100 && y < 130) spread += std::abs(out[k] - truth[k]) > 60;  // below the bar
            }
    check(moved == 0, "the interface is as in the picture after it, at most off by", moved);
    check(spread < 40, "nothing of the interface beside it, places", spread);
    Picture cut[2] = {made_up(0, 0), made_up(300, 37)};
    for (size_t k = 0; k < cut[1].size(); k++)
        if (k % 4 != 3) cut[1][k] /= 4;  // another place, and a darker one
    const double after = psnr(between(cut, cut, 0.5f, 1), cut[1]);
    check(after > 60, "after a cut the picture after it, dB", after);
    return g_failed;
}
