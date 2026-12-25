// nvn_window_grab.h: the copies, called by gpu_present under the GPU lock.
#include "nvn_window_grab.h"

#include <mutex>
#include <vector>

#include "nvn_vk.h"

namespace nx::nvn {

using namespace vk;

uint64_t frame_recording_serial();  // nvn_frames.cpp

namespace {

struct Slot {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint32_t* texels = nullptr;  // mapped for good
    uint64_t size = 0;
    uint64_t serial = 0;  // the submit that writes it
    int width = 0, height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    bool busy = false;
};

std::mutex g_lock;  // g_grab only
WindowGrab g_grab;
Slot g_slots[4];  // as many as submits can be in flight
bool g_failed = false;

bool make(Slot& s, uint64_t size) {
    VkDevice d = vk_device();
    if (s.buffer) p_vkDestroyBuffer(d, s.buffer, nullptr);
    if (s.memory) p_vkFreeMemory(d, s.memory, nullptr);
    s = {};
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (p_vkCreateBuffer(d, &bi, nullptr, &s.buffer) != VK_SUCCESS) return false;
    VkMemoryRequirements req{};
    p_vkGetBufferMemoryRequirements(d, s.buffer, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    const VkMemoryPropertyFlags plain = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    VkPhysicalDeviceMemoryProperties types{};
    p_vkGetPhysicalDeviceMemoryProperties(vk_physical(), &types);
    ai.memoryTypeIndex = memory_type(req.memoryTypeBits, plain);
    for (uint32_t k = 0; k < types.memoryTypeCount; k++) {  // cached when there is one: the CPU reads every texel
        const VkMemoryPropertyFlags want = plain | VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
        if ((req.memoryTypeBits >> k & 1) && (types.memoryTypes[k].propertyFlags & want) == want) {
            ai.memoryTypeIndex = k;
            break;
        }
    }
    void* p = nullptr;
    if (p_vkAllocateMemory(d, &ai, nullptr, &s.memory) != VK_SUCCESS ||
        p_vkBindBufferMemory(d, s.buffer, s.memory, 0) != VK_SUCCESS ||
        p_vkMapMemory(d, s.memory, 0, VK_WHOLE_SIZE, 0, &p) != VK_SUCCESS)
        return false;
    s.texels = static_cast<uint32_t*>(p);
    s.size = size;
    return true;
}

bool known_format(VkFormat f) {
    return f == VK_FORMAT_R8G8B8A8_UNORM || f == VK_FORMAT_R8G8B8A8_SRGB || f == VK_FORMAT_B8G8R8A8_UNORM ||
           f == VK_FORMAT_B8G8R8A8_SRGB || f == VK_FORMAT_A2B10G10R10_UNORM_PACK32;
}

void hand_over(Slot& s, const WindowGrab& grab) {
    static std::vector<uint32_t> out;
    out.assign(s.texels, s.texels + size_t(s.width) * s.height);
    if (s.format == VK_FORMAT_B8G8R8A8_UNORM || s.format == VK_FORMAT_B8G8R8A8_SRGB)
        for (uint32_t& t : out) t = (t & 0xff00ff00u) | (t >> 16 & 0xff) | (t & 0xff) << 16;
    else if (s.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32)
        for (uint32_t& t : out) t = 0xff000000u | (t >> 2 & 0xff) | (t >> 12 & 0xff) << 8 | (t >> 22 & 0xff) << 16;
    s.busy = false;
    grab.sink(out.data(), s.width, s.height);
}

}  // namespace

void set_window_grab(WindowGrab grab) {
    std::lock_guard lk(g_lock);
    g_grab = std::move(grab);
}

void window_grab_record(VkCommandBuffer cb, GpuImage& img, const int32_t* crop) {
    std::lock_guard lk(g_lock);
    if (!g_grab.sink || g_failed || !g_grab.wanted()) return;
    int left = 0, top = 0, width = int(img.width), height = int(img.height);
    if (crop && crop[2] > 0 && crop[3] > 0 && crop[0] >= 0 && crop[1] >= 0 && crop[0] + crop[2] <= width &&
        crop[1] + crop[3] <= height)
        left = crop[0], top = crop[1], width = crop[2], height = crop[3];
    if (!known_format(img.format) || width * 9 != height * 16) {
        log("nvn: window grab: not from a %dx%d picture of format %d", width, height, int(img.format));
        g_failed = true;
        return;
    }
    Slot* s = nullptr;
    for (Slot& k : g_slots)
        if (!k.busy) s = &k;
    if (!s) return;  // the GPU is behind: this picture is skipped
    const int x0 = g_grab.x * width / 1920, y0 = g_grab.y * height / 1080;
    const int w = g_grab.width * width / 1920, h = g_grab.height * height / 1080;
    const uint64_t size = uint64_t(w) * h * 4;
    if (s->size < size && !make(*s, size)) {
        log("nvn: window grab: no memory for the copies");
        g_failed = true;
        return;
    }
    transition(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy r{};
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    r.imageOffset = {left + x0, top + y0, 0};
    r.imageExtent = {uint32_t(w), uint32_t(h), 1};
    p_vkCmdCopyImageToBuffer(cb, img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s->buffer, 1, &r);
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
    s->busy = true, s->serial = frame_recording_serial();
    s->width = w, s->height = h, s->format = img.format;
}

void window_grab_collect() {
    std::lock_guard lk(g_lock);
    if (!g_grab.sink) return;
    for (;;) {  // oldest first
        Slot* next = nullptr;
        for (Slot& s : g_slots)
            if (s.busy && (!async_gpu() || s.serial <= frame_completed()) && (!next || s.serial < next->serial)) next = &s;
        if (!next) return;
        hand_over(*next, g_grab);
    }
}

}  // namespace nx::nvn
