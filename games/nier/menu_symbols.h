// The symbols on the tabs of the game's own menu, for the second screen's (SecondScreen.TABS). None of them is in this
// repository: they are cut on the device out of the texture that the game draws its menu and the minimap's frame from, so
// they are there as soon as the game shows either.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "logo.h"

namespace nier::live {

// That texture (NVN's format number: ASTC 6x6). The game has others like it.
constexpr uint32_t kSheetSide = 1024, kSheetFormat = 0x7d;

constexpr int kSymbols = 5;       // of the map, the quests, the items, the weapons and the skills
constexpr int kSymbolSide = 30;   // texels; the game draws them so over a square of 28

// The symbols next to each other. `tiled`: the texture as the game has it in its memory, in blocks of `gobs` (0: as many as
// its size asks for). Empty when they are not in it, and `why` says what is there instead, for the log.
LogoPicture menu_symbols(const std::vector<uint8_t>& tiled, uint32_t gobs, std::string& why);

}  // namespace nier::live
