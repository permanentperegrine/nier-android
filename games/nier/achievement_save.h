// Which achievements a save proves to be earned, for those from before the port listened to the game (achievement_record.cpp).
// Only what follows from it for certain: what cannot be told is left out. SPOILERS: it names places of the story.
// Pure: tests/achievement_save_test.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace nier::achievements {

constexpr size_t kSaveSize = 0x39ed0;

// What the save notes of the story by name, sorted: "Flags/ft_RC" (an access point), "SceneState/Route/A" (how things are).
// Empty when there is no such text in it, as in a new game that was never saved.
std::vector<std::string> story_marks(const uint8_t* save, size_t size);

// A bit for each number. `save`: the block a save holds (gear.h); `pods`: a bit for each of the three that the player has.
uint64_t proven(const uint8_t* save, size_t size, uint32_t pods);

}  // namespace nier::achievements
