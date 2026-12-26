#pragma once
// NX_SKIP_HIDDEN=1 (nvn_skip_hidden.cpp): objects that left no pixel are not drawn for a few frames.
#include <cstdint>

#include "nvn_vk.h"

namespace nx::nvn {

enum class SkipPass { None, Shadow, Depth, Scene };  // of a draw: into a shadow map, the depth filled first, the lit scene
struct SkipDraw {
    SkipPass pass = SkipPass::None;
    uint64_t indices = 0, target = 0;  // guest addresses; target: which shadow map and part of it
    uint32_t count = 0, instances = 1;
    int32_t base = 0;
};

// On the replaying thread, under the GPU lock.
bool skip_hidden_on();
void skip_begin_submit(VkCommandBuffer cb, uint64_t serial);  // no pass open
bool skip_draw(const SkipDraw& d);                            // true: leave it out
uint64_t skip_left_out();                                     // draws of this submit so far
// Around the draw call of the draw skip_draw said false to, inside its pass. -1: not tested this time.
int32_t skip_test_begin(VkCommandBuffer cb);
void skip_test_end(VkCommandBuffer cb, int32_t query);

}  // namespace nx::nvn
