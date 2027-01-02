// The 3D scene made larger with FSR 1 instead of a linear blit. NX_UPSCALE=0 the game's own copy (default), 1 FSR 1 (EASU and
// RCAS), 2 without the sharpening (EASU alone, one pass less), 3 after Snapdragon GSR 1 (one pass that sharpens, for the least work).
// NX_UPSCALE_SHARP=<stops>: 0 the sharpest, 0.6 by default; for 1 and 3.
#pragma once

#include <cstdint>

#include <vulkan/vulkan_core.h>

namespace nx::nvn {

struct GpuImage;

struct UpscaleCopy {
    bool from_scene;  // is_r11g11b10
    VkFormat to_format;
    uint32_t from_width, from_height, to_width, to_height;  // of the images
    int32_t from[4], to[4];                                 // x, y, width, height
};
// Is this copy the finished 3D scene on its way into the window texture? Told by its formats, and because it fills its target.
bool upscale_wanted(const UpscaleCopy& c);

// The copy drawn, if NX_UPSCALE is on and it is that one; false: nothing was recorded. Outside passes. `flags` as in
// nvn_copy.cpp (4 and 8: mirrored in x and y).
bool upscale_copy(VkCommandBuffer cb, GpuImage& src, const int32_t from[4], GpuImage& dst, const int32_t to[4], uint32_t flags);

}  // namespace nx::nvn
