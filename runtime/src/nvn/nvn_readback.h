// A buffer the GPU copies a picture into and the CPU reads when that submit has finished (nvn_window_grab.cpp,
// nvn_ui_quads.cpp).
#pragma once

#include "nvn_vk.h"

namespace nx::nvn {

struct Readback {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint32_t* texels = nullptr;  // mapped for good
    uint64_t size = 0;
    uint64_t serial = 0;  // the submit that writes it
    int width = 0, height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    bool busy = false;
};

bool readback_make(Readback& s, uint64_t size);  // freed first when it was smaller
// `img` (in TRANSFER_SRC_OPTIMAL) from x, y, width x height texels of 4 bytes, into `s`, which is then busy.
void readback_copy(VkCommandBuffer cb, const GpuImage& img, int x, int y, int width, int height, Readback& s);
bool readback_done(const Readback& s);

}  // namespace nx::nvn
