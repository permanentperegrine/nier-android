#pragma once
// NX_PERF_TEST=4 ("Hidden objects", nvn_hidden_test.cpp): how much of what a frame draws leaves no pixel.
#include <cstdint>

#include "nvn_vk.h"

namespace nx::nvn {

// On the replaying thread, under the GPU lock.
void hidden_begin_submit(VkCommandBuffer cb, uint64_t serial);  // no pass open
// Around one draw call, inside its pass. -1: not counted.
int32_t hidden_begin_draw(VkCommandBuffer cb, const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t address, uint32_t count,
                          uint32_t instances);
void hidden_end_draw(VkCommandBuffer cb, int32_t query);

}  // namespace nx::nvn
