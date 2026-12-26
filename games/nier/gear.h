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

    std::vector<Weapon> weapons;
    std::vector<Program> programs;
    std::vector<Chip> chips;
    Sets sets[2] = {};
    uint32_t loadout = 0;  // the one in use, 0 to 2
    bool operator==(const Gear&) const = default;
};

// Offsets in the save-shaped block. The items are at 0x30570.
constexpr uint32_t kGearFrom = 0x31d70, kGearTo = 0x3871c;

// `word` gives the 32 bits at an offset between kGearFrom and kGearTo. False when anything there is not as expected: then
// it is another version's block, or none.
bool read_gear(const std::function<uint32_t(uint32_t)>& word, Gear& out);

// The number in the key of a weapon's (CORE_WP_NAME_1070), a program's (CORE_ACT_SKILL_NAME_01) and a chip's name
// (CORE_PSV_SKILL_NAME_338).
constexpr const char *kWeaponNames = "CORE_WP_NAME_", *kProgramNames = "CORE_ACT_SKILL_NAME_", *kChipNames = "CORE_PSV_SKILL_NAME_";
constexpr uint32_t name_number(uint32_t id) { return id < 2000 ? id : id % 1000; }

// ---- the game's code, for recordings ----

// The function that starts at `address`, or that it is in (`inside`): from its first instruction to behind its last one,
// told by the usual first instructions, its branches and what ends it. Empty when it is not found. `word` gives the
// instruction at an address, 0 outside the code.
Range find_function(const std::function<uint32_t(uint64_t)>& word, uint64_t address, bool inside);
// The functions it calls or ends with a jump to.
std::vector<uint64_t> calls_of(const std::function<uint32_t(uint64_t)>& word, Range function);
// Where 32 bits are stored at one of these offsets from a register, or the offset itself is made (MOVZ): offset and address.
std::vector<std::pair<uint32_t, uint64_t>> find_stores(Range text, const std::vector<uint32_t>& offsets);

}  // namespace nier::live
