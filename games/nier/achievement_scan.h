// Finds in the game's code where it unlocks its achievements, by number (achievement_record.cpp).
// Pure: tests/achievement_scan_test.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace nier::achievements {

struct Site {
    uint64_t at = 0, to = 0;  // where the call is, and what it calls
    int number = -1;          // -1: worked out when the game runs
};

struct Target {
    uint64_t function = 0;
    int argument = 0;  // which one is the number
};

// Every call to one of `targets` (also those that end a function), in the order of the code at `base`.
std::vector<Site> find_sites(uint64_t base, const uint32_t* text, size_t words, const std::vector<Target>& targets);

}  // namespace nier::achievements
