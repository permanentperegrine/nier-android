// Finds in the game's code what belongs to the change of the character that is played: for the recording of it
// (pair_record.cpp). Pure: tests/pair_scan_test.cpp.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "../../runtime/src/guest_code.h"

namespace nier::pair {

struct Wanted {
    std::vector<uint64_t> functions;                    // all of them, with what they call
    std::vector<uint64_t> callers_of;                   // who calls these, and who calls those
    std::vector<uint64_t> names;                        // addresses of texts: what the game binds to these names
    std::vector<uint64_t> globals;                      // addresses in the data: who uses them
    std::vector<std::pair<uint32_t, uint32_t>> fields;  // offsets in an object that do not fit in an instruction, from and to
    uint32_t flags = 0;                                 // the offset of a word: who writes it (0: nobody)
};

struct Piece {
    uint64_t from = 0, to = 0;
    int rank = 0;  // 0: needed first
    std::string why;
};

// The pieces of code, the most needed first, together at most `most` bytes; none twice. `pointers`: the module's data.
std::vector<Piece> find_code(const nx::GuestCode& code, uint64_t base, const uint32_t* text, size_t words,
                             const std::vector<std::pair<const uint64_t*, size_t>>& pointers, const Wanted& wanted, uint64_t most);

std::string base64(const uint8_t* p, size_t n);

}  // namespace nier::pair
