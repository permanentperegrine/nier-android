// Has the game itself use an item that was tapped on the second screen: its own function for the pause menu's "Use",
// called on the game's thread between two frames of play, so that the effect, the count and the sound are the game's.
#pragma once

#include <cstdint>
#include <functional>

namespace nx {
struct CPU;
}

namespace nier::use {

// Offsets in the main module.
struct Code {
    uint64_t tick = 0;     // the item manager's work of each frame; not called while a menu is open
    uint64_t use = 0;      // use(manager, item's number, 1.0f)
    uint64_t can_use = 0;  // can_use(anything, item's number): whether the menu lets it be used now
    uint64_t player = 0;   // player(): the one played, or null
    uint64_t manager = 0;  // where the address of the item manager is
    uint64_t flags = 0;    // where the address of the frame's flags is
};

// Follows the pause menu's calls to those functions. `word` gives the instruction at an offset (0 outside the code).
// False with the reason in `why` when anything is not as in update 1.0.3: then nothing may be called,
// but `out` has tick, manager and flags when those were found (tick != 0).
bool find_code(const std::function<uint32_t(uint64_t)>& word, Code& out, const char*& why);

enum Answer { kNone, kWaiting, kUsed, kRefused, kPaused };

void install();              // once, before the game starts
bool ready();                // whether items can be used from the panel
void request(uint32_t id);   // from any thread
// The same for something else than an item: `work` gets the address of the one played, on the game's thread, and says whether
// it was done. `id` is for answer().
using Work = std::function<bool(nx::CPU&, uint64_t player)>;
void request_work(uint32_t id, Work work);
void install_gear(uint64_t base, const std::function<uint32_t(uint64_t)>& word);  // gear_use.h, called by install()
bool paused();               // whether a menu or the pause screen has stopped the game. From any thread; cheap
uint64_t items();            // the address of the player's items as the game's own item manager has it, 0: not known. From any thread
uint64_t player();           // the address of the one played, as of the last frame of play, or 0. From any thread; cheap
bool player_present();       // whether the game has had someone to play for a second, in play. From any thread; cheap
bool in_play();              // whether there is someone to play right now, and no menu, load or scene. From any thread; cheap
bool watched();                // whether the game has been played and its code is as expected
bool in_event(uint32_t (&flags)[2]);  // whether the game plays a scene of its own, and the frame's flags. From any thread; cheap
// Whether these of the frame's flags, at +4 and +0x24, are a load's, once the play has stopped. As recorded on a device in loads
// of a save and in transports between access points: the first one's 8 comes before the play stops and goes a few frames
// after, about when the other's 0x8000 comes, which stays until the first frame of play. No pause had either.
constexpr bool load_flags(uint32_t at_4, uint32_t at_24) { return (at_4 & 8) || (at_24 & 0x8000); }
bool loading();              // whether the game shows its loading screen. From any thread; cheap
Answer answer(uint32_t& id);  // to the last request, for a few seconds

}  // namespace nier::use
