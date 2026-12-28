// NX_FAR_DETAIL: the game's choice between an object's versions, made to see distant ones smaller.
#pragma once

#include <cstdint>

namespace nier::far_detail {

// main: where the game's code is loaded; size: of its text. Does nothing where the code is not the one it knows.
void install(uint64_t main, uint64_t size);

}  // namespace nier::far_detail
