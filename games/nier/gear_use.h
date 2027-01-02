// Changes what the player has equipped when it is tapped on the second screen, the way the game does it: the same words of
// the player's data, then the functions that the pause menu calls when it closes. On the game's thread between two frames of
// play. The part without the runtime is tested in tests/gear_use_test.cpp.
#pragma once

#include <cstdint>
#include <functional>

#include "gear.h"

namespace nx {
struct CPU;
}

namespace nier::use {

struct Change {
    enum What : uint32_t { kSet, kWeapon, kLoadout, kProgram, kPod } what;
    uint32_t set;     // kSet, kWeapon: 0 or 1; kProgram, kPod: the pod, 0 to 2
    uint32_t slot;    // kWeapon: 0 light, 1 heavy
    uint32_t id;      // kWeapon: the weapon, 0: bare fists; kLoadout: 0 to 2; kProgram: the program
};

constexpr uint32_t kSetInUse = 0x107b8;  // in the object of the one played: the set in hand, 0 or 1; 2: something else is
constexpr uint32_t kPodOut = 0x10800;    // there too: the pod that is out, 0 to 2
constexpr uint32_t kEntityKind = 0x5c8;  // there too: 0x10000 2B, 0x10100 A2, 0x10200 9S

// Which record of the sets the game takes for a character (main+6fd710), -1: not one that has them.
int sets_of(uint32_t kind);
// Whether the weapon can go there: one of the player's, or none; 9S has no heavy one.
bool can_equip(const live::Gear& gear, int who, const Change& change);
// A set after a weapon was put in one of its places. The one that was there goes to the other place if the weapon comes
// from there (main+72cc4c).
void equip(uint32_t (&set)[2], uint32_t slot, uint32_t id);
// Whether a loadout has the OS chip: without it the player dies.
bool has_os_chip(const live::Gear& gear, uint32_t loadout);

// Whether the game's code for all this is that of update 1.0.3. `word` gives the instruction at an offset of the main module.
bool gear_code_known(const std::function<uint32_t(uint64_t)>& word);

// The same for taking another pod.
bool pod_code_known(const std::function<uint32_t(uint64_t)>& word);
bool pod_box_known(const std::function<uint32_t(uint64_t)>& word);  // and for keeping the game's box for it away
// The button to press for another pod, as in the player's pressed buttons, 0: none. `pods` has a bit for each that there is.
uint32_t pod_button(uint32_t pods, uint32_t out, uint32_t wanted);

bool has_pod(uint32_t pod);               // as of the last second of play. From any thread; cheap
void watch_pods(nx::CPU& c);              // for that, on the game's thread now and then
bool heal_code_known(const std::function<uint32_t(uint64_t)>& word);  // the same for show_heal()
// The light and the sound with which a healing item (0 to 3) is used in play. The game's use() leaves them to its caller.
void show_heal(nx::CPU& c, uint64_t player, uint32_t item);
bool sounds_code_known(const std::function<uint32_t(uint64_t)>& word);  // the same for play_sounds()
// The sounds of the game's own menu for a tap on the panel, played by the game.
enum Sound : uint32_t { kMove, kConfirm, kSounds };
void request_sound(Sound s);    // from any thread
void play_sounds(nx::CPU& c);   // those asked for, on the game's thread in each frame of play
bool earned_code_known(const std::function<uint32_t(uint64_t)>& word);
// For an achievement's popup: the sound of a healing item, as the game has none of its own for achievements. It is played from the
// game's own thread for sounds, so that it is heard over a menu or a shop too. From any thread.
void request_earned_sound();
bool gear_ready();                        // whether changes can be made
bool pods_ready();                        // whether another pod can be taken
void release_pod_button();                // on the game's thread, once a frame
void request_change(const Change& c);     // from any thread; answer() of item_use.h has what became of it, with kGearRequest
constexpr uint32_t kGearRequest = ~0u;    // in place of an item's number

}  // namespace nier::use
