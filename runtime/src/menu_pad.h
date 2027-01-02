// The controller while an activity's menu has it (platform_android_input.cpp): what the menu is told, and what is left for the
// game. The game gets none of it meanwhile, and a button that was down when the menu closed only once it has been let go.
#pragma once

#include <cstdint>

#include "platform.h"

namespace nx::plat {

class MenuPad {
public:
    // To the activity's onPad(int). The first five are a state, told when it changes; the others are presses.
    enum Word : char { kStill, kGoUp, kGoDown, kGoLeft, kGoRight, kOk, kAway, kTabBefore, kTabNext, kPageBefore, kPageNext };

    // `pad` is what is held at this moment: it does not count for the menu until it has been let go.
    void take(bool on, const PadState& pad) {
        if (on == on_) return;
        on_ = on;
        held_ = pad.buttons, way_ = way(pad);
        if (!on) kept_ = pad.buttons;
    }
    // After each change of the controller. tell(Word) for what the menu is to know.
    template <class Tell>
    void changed(const PadState& pad, Tell tell) {
        kept_ &= pad.buttons;
        if (!on_) return;
        const uint64_t fresh = pad.buttons & ~held_;
        held_ = pad.buttons;
        if (const Word now = way(pad); now != way_) tell(way_ = now);
        static constexpr struct {
            uint64_t button;
            Word word;
        } kWords[] = {{kL, kTabBefore}, {kR, kTabNext}, {kZL, kPageBefore}, {kZR, kPageNext}, {kA, kOk}, {kB, kAway}};
        for (const auto& w : kWords)
            if (fresh & w.button) tell(w.word);
    }
    PadState for_game(PadState pad) const {
        if (on_) return {};
        pad.buttons &= ~kept_;
        return pad;
    }

private:
    Word way(const PadState& p) const {
        if (p.buttons & kUp) return kGoUp;
        if (p.buttons & kDown) return kGoDown;
        if (p.buttons & kLeft) return kGoLeft;
        if (p.buttons & kRight) return kGoRight;
        // The stick: past the half, and until it is well back.
        const int32_t x = p.lx < 0 ? -p.lx : p.lx, y = p.ly < 0 ? -p.ly : p.ly;
        if ((x > y ? x : y) < (way_ == kStill ? kStickMax / 2 : kStickMax / 3)) return kStill;
        if (x > y) return p.lx < 0 ? kGoLeft : kGoRight;
        return p.ly < 0 ? kGoDown : kGoUp;
    }

    bool on_ = false;
    uint64_t held_ = 0, kept_ = 0;  // as of the last change; not for the game until it is let go
    Word way_ = kStill;
};

}  // namespace nx::plat
