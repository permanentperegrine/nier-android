// Whether the credits roll. Neither the frame's flags (item_use.h) nor the films tell: the play has stopped then without a
// pause, as in the main menu. The game's own word for it is 1 from where it starts them, after any of its endings, to
// where it takes them down.
#pragma once

#include <cstdint>
#include <functional>

namespace nier::use {

constexpr uint64_t kCreditsRoll = 0x12c4ad0;  // where the address of that word is, in the main module
constexpr uint64_t kPhase = 0x12b5e50;        // and that of the number of the part of the game that runs

// Whether the code around both is update 1.0.3's. `word` gives the instruction at an offset (0 outside the code).
bool credits_code_known(const std::function<uint32_t(uint64_t)>& word);

// After one of its endings the game forgets to put the word back: that of the part below, where it only counts while that
// part runs. From one thread.
class Credits {
public:
    bool take(bool rolls, uint32_t phase) {
        if (!rolls) return left_ = false;
        if (phase == kForgets) return left_ = true;
        return !left_ || (phase > kMainMenu && phase < kForgets);  // those between are for the endings
    }

private:
    static constexpr uint32_t kMainMenu = 0xf00, kForgets = 0xf60;
    bool left_ = false;
};

}  // namespace nier::use
