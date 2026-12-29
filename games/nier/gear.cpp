#include "gear.h"


namespace nier::live {

namespace {

constexpr uint32_t kWeapons = 0x31d70, kWeaponSize = 20, kWeaponSlots = 80;    // id, level, new, its story new, defeated
constexpr uint32_t kPrograms = 0x323b4, kProgramSize = 8, kProgramSlots = 32;  // id, level
constexpr uint32_t kLoadout = 0x324b4;
constexpr uint32_t kChips = 0x324bc, kChipSize = 48, kChipSlots = 300;  // row, id, kind, level, cost, place in each loadout
constexpr uint32_t kSets = 0x386f4, kSetsSize = 20;                     // four weapons and a number that is not known
constexpr uint32_t kPodPrograms = 0x38734;                              // of each pod: the number of its program, 0: none

bool in(uint32_t v, uint32_t from, uint32_t to) { return v >= from && v < to; }
bool none(uint32_t id) { return id == kNone || id == 0; }  // 0: a slot never written

}  // namespace

bool read_gear(const std::function<uint32_t(uint32_t)>& word, Gear& out, uint32_t* bad) {
    Gear g;
    const auto refuse = [&](uint32_t at) { return bad ? (*bad = at, false) : false; };
    for (uint32_t k = 0; k < kWeaponSlots; k++) {
        const uint32_t at = kWeapons + k * kWeaponSize, id = word(at), level = word(at + 4);
        if (none(id)) continue;
        if (!in(id, 1000, 2000) || !in(level, 1, 5)) return refuse(at);
        g.weapons.push_back({id, level});
    }
    for (uint32_t k = 0; k < kProgramSlots; k++) {
        const uint32_t at = kPrograms + k * kProgramSize, id = word(at), level = word(at + 4);
        if (none(id)) continue;
        if (!in(id, 2000, 3000) || level > 10) return refuse(at);
        g.programs.push_back({id, level});
    }
    g.loadout = word(kLoadout);
    if (g.loadout == kNone) g.loadout = 0;
    if (g.loadout > 2) return refuse(kLoadout);
    for (uint32_t k = 0; k < kChipSlots; k++) {
        const uint32_t at = kChips + k * kChipSize, id = word(at + 4);
        if (none(id)) continue;
        Gear::Chip c{id, word(at + 12), word(at + 16), {}};
        if (!in(id, 3000, 4000) || c.level > 8 || c.cost > 200) return refuse(at);
        for (uint32_t j = 0; j < 3; j++) c.in[j] = word(at + 20 + 4 * j) != kNone;
        g.chips.push_back(c);
    }
    for (uint32_t who = 0; who < 2; who++)
        for (uint32_t k = 0; k < 4; k++) {
            const uint32_t id = word(kSets + who * kSetsSize + 4 * k);
            if (!none(id) && !in(id, 1000, 2000)) return refuse(kSets + who * kSetsSize + 4 * k);
            g.sets[who].weapon[k / 2][k % 2] = id == kNone ? 0 : id;
        }
    for (uint32_t k = 0; k < Gear::kPods; k++) {
        uint32_t number = word(kPodPrograms + 4 * k);
        if (number == kNone) number = 0;
        if (number >= 1000) return refuse(kPodPrograms + 4 * k);
        g.pod[k] = number ? kFirstProgram + number : 0;
    }
    out = std::move(g);
    return true;
}

}  // namespace nier::live
