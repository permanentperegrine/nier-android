// Which quest an objective on the map is of. The list of the pause menu's map (map_store.h) does not say it, only which of
// the game's objects each of its entries stands for. That object has it, and the game's own function gives the object: the
// pause menu calls it for the entry below the cursor. Called here on the game's thread now and then, in play.
// The part without the runtime is tested in tests/marker_quest_test.cpp.
#pragma once

#include <cstdint>
#include <functional>

namespace nx {
struct CPU;
}

namespace nier::use {

constexpr int kQuestList = 5, kStoryList = 6;  // of the map's lists: the side quests' objectives and the story's
constexpr int kNoQuest = -1;                   // not known
constexpr int kNewQuest = 999;                 // one that is there to be taken on, in the game's own numbers

// The game's number of a quest there has its decimal digits as hexadecimal ones: 0x120 is q120.
int quest_number(uint32_t digits);

// Whether the game's code for this is that of update 1.0.3. `word` gives the instruction at an offset of the main module.
bool marker_code_known(const std::function<uint32_t(uint64_t)>& word);

void install_markers(uint64_t base, const std::function<uint32_t(uint64_t)>& word);  // called by install() of item_use.h
void watch_markers(nx::CPU& c);  // on the game's thread in play, now and then
// The quest of an entry of kQuestList, `words` as in StoredMarker, as of the last look. From any thread.
int quest_of(const uint32_t* words);

}  // namespace nier::use
