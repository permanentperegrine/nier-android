// NX_FRAME_GEN=1: a made-up picture between every two of the game's, so that a 120 Hz screen has a new one at each refresh while
// the game runs at 60. The movement of each small part of the picture is looked for in the game's last two pictures, from coarse
// to fine, and the one in between is put together from both. Nothing in the game changes: it knows of no movements that could be
// asked for. As the picture in between needs the one after it, that one is shown half a frame later than it could be.
//
// The interface stays as it is: the 3D scene is copied into the window texture before anything is drawn over it, and a small copy
// is taken then (framegen_scene). What differs from it in the finished picture is interface, and is not moved. A frame without
// that copy (films, screens without a scene) gets no picture before it.
#pragma once

#include <cstdint>

#include <vulkan/vulkan_core.h>

namespace nx::nvn {

struct GpuImage;

bool framegen_on();  // the setting, unless the device cannot (its pipelines failed)

// All under the GPU lock, outside passes.
// After a copy into `dst`: is it the scene's into the window texture, the interface still to come?
bool framegen_is_scene(uint32_t from_format, const GpuImage& dst, const int32_t to[4]);
void framegen_scene(VkCommandBuffer cb, GpuImage& dst);
// A finished picture is about to be shown (its texture, as image_of takes it). True: there is one before it to go with it, whose
// texture is in *before.
bool framegen_ready(const GpuImage& picture, uint64_t* before);
// Of each finished picture, in the order they are shown: what the next one needs of it.
void framegen_keep(VkCommandBuffer cb, GpuImage& picture, uint64_t texture);
// After framegen_keep of `picture`: the one at `phase` of the way from `before` (0) to it (1). Null: failed.
GpuImage* framegen_between(VkCommandBuffer cb, GpuImage& before, GpuImage& picture, float phase);
void framegen_pause(bool on);  // no pictures for a while: framegen_scene does nothing
void framegen_forget();        // the next picture has none before it
// Around framegen_keep, framegen_between and the pass that shows it, in one command buffer: the GPU's time for them.
void framegen_clock_begin(VkCommandBuffer cb);
void framegen_clock_end(VkCommandBuffer cb);
struct FramegenTimes { double keep = 0, moves = 0, draw = 0, show = 0; };  // ms
FramegenTimes framegen_take_times();  // averaged since the last call; 0: not known
double framegen_gpu_ms();             // all of it, lately
void framegen_has_room(bool on);      // the screen has refreshes for the made-up pictures: what they take of the GPU is kept free
bool framegen_has_room();

}  // namespace nx::nvn
