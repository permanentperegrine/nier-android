// Records what the game still does of its achievements on the Switch, by number: which it unlocks and from where, and what it
// answers when asked which are unlocked. It only listens and asks; it shows nothing. Into Download/nier-achievements.txt, which
// the exported logs hold. Offsets from the game's code are in it, so there is none of it in the build for others.
#pragma once

#include <cstdint>
#include <vector>

namespace nx {
struct CPU;
}

namespace nier::achievements {

#if !defined(NX_PUBLIC)
void install();          // once, before the game starts
void tick(nx::CPU& c);   // on the game's thread, in each frame of play; changes the registers
// The functions behind the two calls, for the recording of the code (pair_record.cpp): known once the game runs.
std::vector<uint64_t> behind();
// For the menu: bits of the numbers unlocked in this session, of those that the game says are or
// that the save proves (achievement_save.h), and how far the counted ones are:
// its 8 counters and the kinds of fish, -1 while there is no save. False: nothing is listened to. From any thread.
struct State {
    uint64_t seen, said;
    int32_t counts[9];
};
bool state(State& s);
#endif

}  // namespace nier::achievements
