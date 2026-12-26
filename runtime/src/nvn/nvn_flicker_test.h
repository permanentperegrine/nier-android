#pragma once
// NX_PERF_TEST=3 ("Flicker test", nvn_flicker_test.cpp): what a frame that is dark every third time is
// drawn from differently, and whether it stops when that is put right.
#include <cstdint>
#include <string>

#include "nvn_vk.h"

namespace nx::nvn {

bool flicker_test_on();
// On the replaying thread, under the GPU lock.
void flicker_begin_submit(uint64_t serial);          // the serial it will get
void flicker_draw(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count);  // g_state holds its buffers
void flicker_dispatch(const ShaderInfo* cs);
void flicker_end_submit(VkCommandBuffer cb);         // no pass open
void flicker_present(VkCommandBuffer cb, GpuImage& shown);

}  // namespace nx::nvn
