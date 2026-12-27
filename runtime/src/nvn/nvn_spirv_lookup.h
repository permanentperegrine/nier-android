// Uniform reads at a computed address whose component is always the same (nvn_spirv_lookup.cpp).
#pragma once

#include <cstdint>
#include <vector>

namespace nx::nvn {

// `out`: the module with each of those components written as a constant. Returns the reads changed; 0: none, `out` is
// not made. `left`: the reads whose component could not be told, which stay as they are.
uint32_t fix_components(const std::vector<uint32_t>& in, std::vector<uint32_t>& out, uint32_t* left = nullptr);

}  // namespace nx::nvn
