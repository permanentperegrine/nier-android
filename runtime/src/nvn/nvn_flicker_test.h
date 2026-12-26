#pragma once
// NX_PERF_TEST=3 ("Flicker test", nvn_flicker_test.cpp): what goes with a light that comes and goes
// from frame to frame.
#include <cstdint>
#include <string>

#include "nvn_vk.h"

namespace nx::nvn {

bool flicker_test_on();
void flicker_restart();  // the test was switched on or off: nothing kept from before counts
// On the replaying thread, under the GPU lock.
void flicker_begin_submit(uint64_t serial);          // the serial it will get
void flicker_draw(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count);  // g_state holds its buffers
// Before flicker_draw: whether the picture is to be copied as it is before this draw, then that, with no pass open.
bool flicker_snap_wanted(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count);
void flicker_snap(VkCommandBuffer cb, const Targets& t);
// A uniform of the draw flicker_draw got last, where the GPU reads it.
void flicker_bound(int stage, int slot, const Upload& u, uint64_t size);
// Texels the CPU wrote go to an image.
void flicker_texels(const GpuImage& img, const Texture::TexelWrite& w);
void flicker_dispatch(const ShaderInfo* cs);
void flicker_end_submit(VkCommandBuffer cb);         // no pass open
void flicker_present(VkCommandBuffer cb, GpuImage& shown);

}  // namespace nx::nvn
