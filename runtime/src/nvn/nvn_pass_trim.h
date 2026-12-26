// What a render pass needs of its targets (nvn_pass_trim.cpp).
#pragma once
#include <cstdint>

namespace nx::nvn {

// Bits 0..7: colour target c is written (and so loaded: a draw may leave pixels as they were). A target no draw of the
// pass needs keeps its contents in memory with nothing loaded into tile memory and nothing stored.
enum : uint32_t {
    kPassDepthRead = 1u << 8, kPassDepthWrite = 1u << 9, kPassStencilRead = 1u << 10, kPassStencilWrite = 1u << 11,
    kPassAll = 0xFFF,
};

// What passes like this one (the same images and first fragment shader: `key`) needed the last time; kPassAll for one not
// seen yet, or one whose needs keep changing.
uint32_t pass_needs_expected(uint64_t key);
// The pass is over: what its draws needed.
void pass_needs_seen(uint64_t key, uint32_t needs);
// A draw needed more than its pass was begun with: the pass was ended for it, which costs a pass.
void pass_needs_missed(uint64_t key, uint32_t needs);
struct PassTrimStats {
    uint64_t passes = 0, unknown = 0, missed = 0;  // begun; of those, not seen before; ended early
};
PassTrimStats pass_trim_take_stats();

}  // namespace nx::nvn
