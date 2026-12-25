// Loops of a shader module cut at a limit (nvn_spirv_loops.cpp).
#pragma once

#include <cstdint>
#include <vector>

namespace nx::nvn {

// `out`: the module with every loop cut after `limit` turns. Returns the loops changed; 0: none, `out` is not made.
uint32_t limit_loops(const std::vector<uint32_t>& in, uint32_t limit, std::vector<uint32_t>& out);

}  // namespace nx::nvn
