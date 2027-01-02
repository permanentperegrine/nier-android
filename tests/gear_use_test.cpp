// games/nier/gear_use_code.cpp: what may be changed from the panel, on made-up data.
//   g++ -std=c++20 -Igames/nier tests/gear_use_test.cpp games/nier/gear_use_code.cpp -o /tmp/gear_use_test && /tmp/gear_use_test
#include <cstdio>

#include "gear_use.h"

using namespace nier::use;
using nier::live::Gear;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}

int main() {
    check(sets_of(0x10000) == Gear::kOthers && sets_of(0x10100) == Gear::kOthers, "2B and A2 share their sets");
    check(sets_of(0x10200) == Gear::kNines && sets_of(0x10203) == Gear::kNines, "9S has others");
    check(sets_of(0x10010) == -1 && sets_of(0) == -1, "nobody else has any");

    Gear g;
    g.weapons = {{1070, 2}, {1220, 1}};
    using C = Change;
    check(can_equip(g, Gear::kOthers, {C::kWeapon, 1, 1, 1220}), "one of the player's weapons");
    check(can_equip(g, Gear::kOthers, {C::kWeapon, 0, 0, 0}), "bare fists");
    check(!can_equip(g, Gear::kOthers, {C::kWeapon, 0, 0, 1260}), "not a weapon that the player lacks");
    check(!can_equip(g, Gear::kOthers, {C::kWeapon, 2, 0, 1070}) && !can_equip(g, Gear::kOthers, {C::kWeapon, 0, 2, 1070}), "not beyond the sets");
    check(!can_equip(g, -1, {C::kWeapon, 0, 0, 1070}), "not with nobody to play");
    check(can_equip(g, Gear::kNines, {C::kWeapon, 0, 0, 1070}) && !can_equip(g, Gear::kNines, {C::kWeapon, 0, 1, 1070}), "9S has only light ones");

    const auto after = [](uint32_t a, uint32_t b, uint32_t slot, uint32_t id, uint32_t c, uint32_t d) {
        uint32_t set[2] = {a, b};
        equip(set, slot, id);
        return set[0] == c && set[1] == d;
    };
    check(after(1070, 1220, 0, 1080, 1080, 1220), "a weapon from the list");
    check(after(1070, 1220, 0, 1220, 1220, 1070), "the set's other weapon: they change places");
    check(after(0, 1070, 0, 1070, 1070, 0), "as recorded on a device: the only one moves, its place is empty");
    check(after(1070, 1220, 1, 0, 1070, 0), "a place emptied");
    check(after(0, 1070, 0, 0, 0, 1070), "an empty place emptied");
    check(after(1070, 1220, 1, 1220, 1070, 1220), "the same weapon again");

    g.chips = {{3338, 1, 2, {true, false, true}}, {3009, 1, 10, {true, true, true}}};
    check(has_os_chip(g, 0) && !has_os_chip(g, 1) && has_os_chip(g, 2) && !has_os_chip(g, 3), "no loadout without the OS chip");
    check(!gear_code_known([](uint64_t) { return 0u; }) && !pod_code_known([](uint64_t) { return 0u; }) && !pod_box_known([](uint64_t) { return 0u; }) && !sounds_code_known([](uint64_t) { return 0u; }) && !heal_code_known([](uint64_t) { return 0u; }) && !earned_code_known([](uint64_t) { return 0u; }), "no unknown code");

    const uint32_t next = pod_button(7, 0, 1), before = pod_button(7, 0, 2);
    check(next && before && next != before, "the pods on both sides have a button each");
    check(pod_button(7, 2, 0) == next && pod_button(7, 0, 2) == before && pod_button(7, 1, 0) == before, "the last pod is before the first");
    check(pod_button(5, 0, 2) == next && pod_button(5, 2, 0) == next && pod_button(3, 1, 0) == next, "pods that there are not are passed over");
    check(!pod_button(7, 1, 1) && !pod_button(1, 0, 1) && !pod_button(7, 3, 0) && !pod_button(7, 0, 3), "nothing to press");
    std::printf("%d failed\n", g_failed);
    return g_failed != 0;
}
