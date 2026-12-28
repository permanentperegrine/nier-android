#pragma once
// NX_SKIP_HIDDEN=1 (nvn_skip_hidden.cpp): objects that left no pixel are not drawn for a few frames.
#include <cstdint>

#include "nvn_skip_bounds.h"
#include "nvn_vk.h"

namespace nx::nvn {

enum class SkipPass { None, Depth, Scene, Shadow };  // of a draw: the depth filled first, the lit scene, a shadow map
struct SkipDraw {
    SkipPass pass = SkipPass::None;
    uint64_t indices = 0;  // guest address
    uint32_t count = 0, instances = 1;
    int32_t base = 0;
    uint64_t place = 0;    // where its instances stand (skip_place), for a shadow map with which part of it; 0: not known
    Seen seen;             // of the depth pass: where it is on the screen, when that is known
    const void* shader = nullptr;  // its vertex shader
    bool far = false;      // of a shadow map: in the part for what is farther away
};

// On the replaying thread, under the GPU lock.
bool skip_hidden_on();
bool skip_shadows_on();  // the shadow maps as well
bool skip_faint_on();    // and what leaves next to nothing in their far part
uint64_t skip_place(const void* matrices, uint64_t size, uint64_t of);
bool skip_hidden_possible();  // whether it can be turned on
// How a draw that is only tested writes no depth. True: pipelines leave depth writes to set_dynamic (core in Vulkan 1.3, which the
// devices without render pass objects have). False: it has a pipeline of its own. The same for the whole session, as they are made once.
// True only on Turnip, where it was played. With every pipeline's depth writes dynamic Qualcomm's own driver (1.0.0-rc2, Adreno 740,
// 802a4035) showed black blocks where there are leaves and grass, and nobody has seen it on another maker's GPU. The original port has
// them fixed everywhere. NX_DEPTH_WRITE=pipeline or dynamic chooses.
bool depth_write_dynamic();
void skip_begin_submit(VkCommandBuffer cb, uint64_t serial);  // no pass open
bool skip_draw(const SkipDraw& d);                            // true: leave it out
bool skip_unseen();                                           // it is drawn for its test only: no depth is to be written
uint64_t skip_left_out();                                     // draws of this submit so far
// Around the draw call of the draw skip_draw said false to, inside its pass. -1: not tested this time.
int32_t skip_test_begin(VkCommandBuffer cb);
void skip_test_end(VkCommandBuffer cb, int32_t query);

}  // namespace nx::nvn
