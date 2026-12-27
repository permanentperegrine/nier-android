// The game's indirect light, left alone while nothing changes it (still_light.h has the why and what is certain).
#pragma once

#include <cstdint>

namespace nier::light {

// The two halves of the solver in the game's code; either 0: this version of the game is not known, nothing is done.
void install(uint64_t add_up, uint64_t solve);

}  // namespace nier::light
