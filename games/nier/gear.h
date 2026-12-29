// What the player has equipped and can equip, out of the block that a save holds (live.cpp has its address): the weapons and
// the two sets of them, the pods' programs, and the chips with the three loadouts. It only reads. No dependency on the
// runtime: tests/gear_test.cpp.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

#include "live_scan.h"

namespace nier::live {

struct Gear {
    struct Weapon {
        uint32_t id, level;
        bool operator==(const Weapon&) const = default;
    };
    struct Program {
        uint32_t id, level;
        bool operator==(const Program&) const = default;
    };
    struct Chip {
        uint32_t id, level, cost;
        bool in[3];  // the loadouts that have it
        bool operator==(const Chip&) const = default;
    };
    // A set's two weapons, 0: none. The game keeps them for 9S (`kNines`) and for whoever else is played.
    struct Sets {
        uint32_t weapon[2][2];
        bool operator==(const Sets&) const = default;
    };
    static constexpr int kOthers = 0, kNines = 1;
    static constexpr uint32_t kPods = 3;

    std::vector<Weapon> weapons;
    std::vector<Program> programs;
    std::vector<Chip> chips;
    Sets sets[2] = {};
    uint32_t loadout = 0;  // the one in use, 0 to 2
    uint32_t pod[kPods] = {};  // the program of each pod, 0: none
    bool operator==(const Gear&) const = default;
};

// Offsets in the save-shaped block. The items are at 0x30570.
constexpr uint32_t kGearFrom = 0x31d70, kGearTo = 0x38740;
constexpr uint32_t kFirstProgram = 2000;  // a pod's word has a program's number without this

// `word` gives the 32 bits at an offset between kGearFrom and kGearTo. False when anything there is not as expected: then
// it is another version's block, or none. `bad`: the offset of what was not.
bool read_gear(const std::function<uint32_t(uint32_t)>& word, Gear& out, uint32_t* bad = nullptr);

// The number in the key of a weapon's (CORE_WP_NAME_1070), a program's (CORE_ACT_SKILL_NAME_01) and a chip's name
// (CORE_PSV_SKILL_NAME_338).
constexpr const char *kWeaponNames = "CORE_WP_NAME_", *kProgramNames = "CORE_ACT_SKILL_NAME_", *kChipNames = "CORE_PSV_SKILL_NAME_",
                     *kPodNames = "CORE_POD_NAME_";
constexpr uint32_t name_number(uint32_t id) { return id < 2000 ? id : id % 1000; }

}  // namespace nier::live
