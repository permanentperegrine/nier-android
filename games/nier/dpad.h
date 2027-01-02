// Other uses for the d-pad while the game is played (NX_DPAD=1; the second screen has what its shortcuts are for): up and down
// bring the camera closer and further away in steps, right keeps the pod firing until it is pressed again, left does nothing.
// In menus, scenes and loads the d-pad is the game's own. The part without the runtime is tested in tests/dpad_test.cpp.
#pragma once

#include <cstdint>
#include <functional>

namespace nx {
struct CPU;
}

namespace nier::dpad {

// Which presses are taken from the game. One that began in play is kept from it until the finger is off, also when a menu has
// opened meanwhile, and one that began in a menu stays the game's.
struct Taker {
    uint64_t was = 0, taken = 0;
    // `held`: the d-pad's buttons that are down. The one that was pressed just now to do something; 0: none, or two at once,
    // which a thumb on one of them can do.
    uint64_t press(uint64_t held, bool in_play) {
        const uint64_t pressed = held & ~was;
        if (in_play) taken |= pressed;
        taken &= held;
        was = held;
        return (pressed & taken) == held && !(held & (held - 1)) ? held : 0;
    }
};

// The camera's distance as a multiple of the game's: near, the game's own and far. Few, so that the way back is never a guess.
constexpr float kDistances[] = {0.65f, 1.0f, 1.6f};
constexpr int kSteps = int(sizeof kDistances / sizeof kDistances[0]), kGames = 1;
constexpr int step(int at, bool closer) {
    const int to = at + (closer ? -1 : 1);
    return to < 0 || to >= kSteps ? at : to;
}

// Whether the game's code for these is that of update 1.0.3. `word` gives the instruction at an offset of the main module.
bool fire_code_known(const std::function<uint32_t(uint64_t)>& word);
bool camera_code_known(const std::function<uint32_t(uint64_t)>& word);

// Whether a call that places the camera, by where in the main module it returns to, gives a distance of its own. Others
// start from how far the camera is already, where a factor would add up, or show one thing from a set place.
bool own_distance(uint64_t back);

void install(uint64_t base, const std::function<uint32_t(uint64_t)>& word);  // once, before the game starts
void tick();  // on the game's thread, in each frame of play

}  // namespace nier::dpad
