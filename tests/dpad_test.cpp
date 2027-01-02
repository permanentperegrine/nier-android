// games/nier/dpad.h: which presses of the d-pad are taken from the game, and the camera's steps.
//   g++ -std=c++20 -Igames/nier -Iruntime/src tests/dpad_test.cpp games/nier/dpad_code.cpp -o /tmp/dpad_test && /tmp/dpad_test
#include <cstdio>

#include "dpad.h"

using namespace nier::dpad;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}

int main() {
    constexpr uint64_t kUp = 1, kRight = 2;
    Taker t;
    check(t.press(kUp, true) == kUp && t.taken == kUp, "a press in play does something, and the game does not get it");
    check(t.press(kUp, true) == 0 && t.taken == kUp, "once, however long it is held");
    check(t.press(kUp, false) == 0 && t.taken == kUp, "nor does the game get it when a menu opens meanwhile");
    check(t.press(0, false) == 0 && t.taken == 0, "until it is let go");
    check(t.press(kUp, false) == 0 && t.taken == 0, "a press in a menu is the game's");
    check(t.press(kUp, true) == 0 && t.taken == 0, "also when the menu closes meanwhile");
    t.press(0, true);
    check(t.press(kUp, true) == kUp, "the next one is not");
    check(t.press(kUp | kRight, true) == 0 && t.taken == (kUp | kRight), "a second one beside it does nothing, but is kept from the game");
    check(t.press(kRight, true) == 0, "nor when the first is let go");
    t.press(0, true);
    check(t.press(kUp | kRight, true) == 0 && t.taken == (kUp | kRight), "two at once do nothing");

    check(kDistances[kGames] == 1.0f, "it starts with the game's distance");
    check(kSteps == 3 && step(0, false) == kGames && step(kSteps - 1, true) == kGames, "one press from near or far is the game's distance");
    int at = kGames, n = 0;
    while (step(at, true) != at) at = step(at, true), n++;
    check(at == 0 && n == kGames, "closer, to the first");
    while (step(at, false) != at) check(kDistances[step(at, false)] > kDistances[at], "further away"), at = step(at, false);
    check(at == kSteps - 1, "to the last");

    const auto nothing = [](uint64_t) { return 0u; };
    check(!fire_code_known(nothing) && !camera_code_known(nothing), "other code is not hooked");
    check(own_distance(0x5584c0) && own_distance(0x558a44), "the steps count behind the player and with a locked target");
    check(!own_distance(0x55b45c) && !own_distance(0x55b3ec), "not where the distance is taken from where the camera is");
    return g_failed != 0;
}
