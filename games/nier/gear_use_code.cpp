#include <algorithm>

#include "gear_use.h"

namespace nier::use {

int sets_of(uint32_t kind) {
    if (kind == 0x10000 || kind == 0x10100) return live::Gear::kOthers;
    if (kind == 0x10200 || kind == 0x10203) return live::Gear::kNines;
    return -1;
}

bool can_equip(const live::Gear& gear, int who, const Change& c) {
    if (who < 0 || c.set > 1 || c.slot > 1 || (who == live::Gear::kNines && c.slot == 1)) return false;
    return !c.id || std::any_of(gear.weapons.begin(), gear.weapons.end(), [&](const auto& w) { return w.id == c.id; });
}

void equip(uint32_t (&set)[2], uint32_t slot, uint32_t id) {
    if (id && set[1 - slot] == id) set[1 - slot] = set[slot];
    set[slot] = id;
}

bool has_os_chip(const live::Gear& gear, uint32_t loadout) {
    constexpr uint32_t kOsChip = 3338;
    return loadout < 3 && std::any_of(gear.chips.begin(), gear.chips.end(), [&](const auto& c) { return c.id == kOsChip && c.in[loadout]; });
}

namespace {

struct Place { uint64_t from, to, hash; };  // FNV-1a over its instructions

bool as_expected(const std::function<uint32_t(uint64_t)>& word, const Place& p) {
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint64_t at = p.from; at < p.to; at += 4) h = (h ^ word(at)) * 0x100000001b3ull;
    return h == p.hash;
}

}  // namespace

bool gear_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr Place kPlaces[] = {  // every place that this relies on
        {0x6fd70c, 0x6fd734, 0x01b63ed7cbe87812ull},  // whose sets
        {0x6ffcc0, 0x6ffd14, 0x53a46bd58cbae203ull},  // the menu closes
        {0x700198, 0x7001d0, 0xf2a951836712831eull},  // where the sets are
        {0x700248, 0x700274, 0x5e492fb148c84cbeull},  // what it calls when they have changed
        {0x225dac, 0x225e40, 0xbdcefc73cf9f5d55ull},  // the weapons in the player's hands, made anew
        {0x2263a8, 0x226490, 0x02d586f0203d829eull},  // from the sets
        {0x226860, 0x226894, 0x5a0d3b03fe7031d9ull},  // and the set in use
        {0x258b38, 0x258b98, 0x5d73f1f977cb88c8ull},
        {0x72cc4c, 0x72cd1c, 0xe1389d0df111e208ull},  // the menu puts a weapon in a set
        {0x747f98, 0x748040, 0x6c6df98ccb5e4b26ull},  // the menu takes another loadout
        {0x6610cc, 0x6612d0, 0xe7d2b46767f30684ull},  // its chips take effect
        {0x6639e0, 0x663a40, 0x84c0c8d313529d32ull},  // whether it has the OS chip
        {0x74befc, 0x74bfe8, 0xe84d505e9601862dull},  // the menu gives a pod a program
        {0x2ac2a8, 0x2ac4cc, 0x2c20c5b038c0f58bull},  // the player takes the other set
        {0x65e2b8, 0x65e2d8, 0x8108501881596d1dull},  // its number
        {0x2598d8, 0x259a98, 0xf1b599d80107e3b2ull},  // the pods take it up
        {0x604e30, 0x604ec0, 0x21af53883bd3f342ull},  // whether there is that pod
    };
    return std::all_of(std::begin(kPlaces), std::end(kPlaces), [&](const Place& p) { return as_expected(word, p); });
}

bool heal_code_known(const std::function<uint32_t(uint64_t)>& word) {
    return as_expected(word, {0x23b660, 0x23b7b8, 0x55075e5b6a85be66ull});  // the player uses a healing item by itself, with the chip for it
}

bool sounds_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr Place kPlaces[] = {
        {0x70d964, 0x70d974, 0x90efdd29622dc4b8ull},  // the pause menu: another entry
        {0x70d6c0, 0x70d6d0, 0x58d59eacae570883ull},  // and one is chosen
    };
    return std::all_of(std::begin(kPlaces), std::end(kPlaces), [&](const Place& p) { return as_expected(word, p); });
}

bool earned_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr Place kPlaces[] = {
        {0x6f50a0, 0x6f50ec, 0x105940d5fb7a3529ull},  // a healing item is used in a menu: its sound
        {0x8c5ca0, 0x8c5cdc, 0x0440d0bdd7b3e9e7ull},  // what plays it, which locks what it shares with other threads
        {0x591c08, 0x591c70, 0xba64406d55c43231ull},  // the thread of the sounds: once a frame, also while the game is paused
        {0x8c7910, 0x8c79b0, 0x892f8f48f6f846beull},  // and the first half of its work
    };
    return std::all_of(std::begin(kPlaces), std::end(kPlaces), [&](const Place& p) { return as_expected(word, p); });
}

bool pod_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr Place kPlaces[] = {
        {0x23d450, 0x23dce0, 0x9b4006be592b7a74ull},  // the player's buttons for the next pod and the one before
        {0x2da414, 0x2da448, 0x9fe9a3114fda3265ull},  // a pod's number is that of its program's place
    };
    return std::all_of(std::begin(kPlaces), std::end(kPlaces), [&](const Place& p) { return as_expected(word, p); });
}

bool pod_box_known(const std::function<uint32_t(uint64_t)>& word) {
    return as_expected(word, {0x6fb4f0, 0x6fb898, 0x0c346b6d5f36d6daull});  // what shows it: when the box is to come
}

uint32_t pod_button(uint32_t pods, uint32_t out, uint32_t wanted) {
    constexpr uint32_t kNext = 0x200, kBefore = 0x400;
    if (out > 2 || wanted > 2 || out == wanted || !(pods >> wanted & 1)) return 0;
    uint32_t next = (out + 1) % 3;
    while (!(pods >> next & 1)) next = (next + 1) % 3;  // ends at `wanted` at the latest
    return next == wanted ? kNext : kBefore;
}

}  // namespace nier::use
