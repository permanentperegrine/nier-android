// The marker that the player can set on the pause menu's map: one, which the game also shows on its minimap, takes away when
// the player gets there, and keeps in its save. A finger held on the second screen's map sets and removes the same one, by
// the functions that the menu calls for it, on the game's thread in play. The height is what the menu takes too: the first
// ground from above.
// The part without the runtime is tested in tests/game_marker_test.cpp.
#pragma once

#include <cstdint>
#include <functional>

namespace nier::use {

constexpr int kMarkerKind = 0xd;  // its picture on the minimap (minimap_marks.h)

bool game_marker_code_known(const std::function<uint32_t(uint64_t)>& word);
void install_game_marker(uint64_t base, const std::function<uint32_t(uint64_t)>& word);  // by install_markers()
bool game_marker_ready();
// The world's x and z. False when there is none, or the player has taken it off the map. From any thread.
bool game_marker(float& x, float& z);
// Answered as a change of gear is (gear_use.h). From any thread.
void set_game_marker(float x, float z);
void remove_game_marker();

}  // namespace nier::use
