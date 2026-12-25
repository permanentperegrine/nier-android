// Has the game itself use an item that was tapped on the second screen: its own function for the pause menu's "Use",
// called on the game's thread between two frames of play, so that the effect, the count and the sound are the game's.
#pragma once

#include <cstdint>
#include <functional>

namespace nier::use {

// Offsets in the main module.
struct Code {
    uint64_t tick = 0;     // the item manager's work of each frame; not called while a menu is open
    uint64_t use = 0;      // use(manager, item's number)
    uint64_t player = 0;   // player(): the one played, or null
    uint64_t manager = 0;  // where the address of the item manager is
};

// Follows the pause menu's calls to those functions. `word` gives the instruction at an offset (0 outside the code).
// False with the reason in `why` when anything is not as in update 1.0.3: then nothing may be called.
bool find_code(const std::function<uint32_t(uint64_t)>& word, Code& out, const char*& why);

enum Answer { kNone, kWaiting, kUsed, kRefused, kPaused };

void install();              // once, before the game starts
bool ready();                // whether items can be used from the panel
void request(uint32_t id);   // from any thread
Answer answer(uint32_t& id);  // to the last request, for a few seconds

}  // namespace nier::use
