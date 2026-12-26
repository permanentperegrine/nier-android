#pragma once
// NX_PERF_TEST=3 ("Flicker test", nvn_flicker_test.cpp): which picture of a frame, and which of its inputs, is different in
// single frames, and with which of the replay's settings it stops.
#include <cstdint>
#include <string>

#include "nvn_vk.h"

namespace nx::nvn {

bool flicker_test_on();
// What the variant being tried changes; all false without the test.
bool flicker_no_early();     // nothing queued before the submit's end
bool flicker_game_waits();   // the game's thread waits until its submit was replayed
bool flicker_no_carry();     // compute results waited for instead of carried on the GPU (nvn_written.cpp)
bool flicker_no_keep();      // geometry copied every frame
int flicker_cap();           // frames a second at most; 0: as set

// On the replaying thread, under the GPU lock.
void flicker_begin_submit(uint64_t serial);          // the serial it will get
void flicker_draw(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count);  // g_state holds its buffers
void flicker_dispatch(const ShaderInfo* cs);
void flicker_end_submit(VkCommandBuffer cb);         // no pass open
void flicker_present(VkCommandBuffer cb, GpuImage& shown);
// Any thread: a compute result as it goes to guest memory.
void flicker_result(uint64_t serial, const uint8_t* to, const uint8_t* bytes, uint64_t size);

}  // namespace nx::nvn
