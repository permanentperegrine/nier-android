// What a menu and the game get of the controller (menu_pad.h).
#include <cstdio>
#include <cstdlib>
#include <string>

#include "menu_pad.h"

using namespace nx::plat;

static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("failed: %s\n", what);
    std::exit(1);
}

int main() {
    MenuPad m;
    PadState p;
    std::string told;
    const auto now = [&](uint64_t buttons, int lx = 0, int ly = 0) {
        p.buttons = buttons, p.lx = lx, p.ly = ly, told.clear();
        m.changed(p, [&](MenuPad::Word w) { told += w; });
        return told;
    };
    const auto is = [](std::initializer_list<char> w) { return std::string(w); };

    check(now(kA | kUp, 20000) == "" && m.for_game(p).buttons == (kA | kUp) && m.for_game(p).lx == 20000, "without a menu all is the game's");
    now(kA);
    m.take(true, p);
    check(!m.for_game(p).buttons && now(kA) == "", "what was held when it opened does not count");
    check(now(0) == "" && now(kA) == is({MenuPad::kOk}) && now(kA) == "", "a press counts once");
    check(now(kA | kDown) == is({MenuPad::kGoDown}) && now(kDown) == "" && now(0) == is({MenuPad::kStill}), "a direction until it is let go");
    check(now(0, 0, kStickMax) == is({MenuPad::kGoUp}) && now(0, 0, int(kStickMax * 0.4)) == "" && now(0, 0, 3000) == is({MenuPad::kStill}), "the stick, up is up");
    check(now(0, -kStickMax, 9000) == is({MenuPad::kGoLeft}) && now(0, kStickMax) == is({MenuPad::kGoRight}) && !m.for_game(p).lx, "to the sides");
    check(now(0, 9000) == is({MenuPad::kStill}) && now(0, 0, int(kStickMax * 0.4)) == "", "not with a little");
    check(now(kL | kZR) == is({MenuPad::kTabBefore, MenuPad::kPageNext}) && now(kX | kPlus) == "", "the shoulder buttons, and none of the rest");
    check(now(kB) == is({MenuPad::kAway}), "back");
    m.take(false, p);
    now(kB);
    check(!m.for_game(p).buttons, "what closed the menu is not the game's");
    now(kB | kY);
    check(m.for_game(p).buttons == kY, "other buttons are");
    now(0), now(kB);
    check(m.for_game(p).buttons == kB, "and the same one again");
    std::puts("menu pad: ok");
}
