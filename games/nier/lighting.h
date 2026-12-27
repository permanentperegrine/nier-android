// The game's indirect light, left alone while nothing changes it (still_light.h has the why and what is certain).
#pragma once

#include <cstdint>

namespace nier::light {

// In the game's code: the two halves of the solver, the check both make of a task first, and the name the first has there.
// 0: this version of the game is not known, nothing is done.
void install(uint64_t add_up, uint64_t solve, uint64_t check, uint64_t name);

}  // namespace nier::light
