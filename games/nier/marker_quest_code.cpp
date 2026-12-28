#include "marker_quest.h"

namespace nier::use {

int quest_number(uint32_t digits) {
    int n = 0;
    for (int shift = 8; shift >= 0; shift -= 4) {
        const int digit = int(digits >> shift & 15);
        if (digit > 9) return kNoQuest;
        n = 10 * n + digit;
    }
    return digits >> 12 || !n ? kNoQuest : n;
}

bool marker_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr struct { uint64_t from, to, hash; } kPlaces[] = {  // FNV-1a over the instructions, as in gear_use_code.cpp
        {0x61ca14, 0x61cac8, 0xc2bf6632b99d27bcull},  // an entry's object
        {0x80b334, 0x80b3bc, 0xbcb4f75edb2ae993ull},  // and its quest, for the text at the cursor
        {0x619948, 0x61995c, 0x9436b6c08f3712d5ull},  // where an entry has what stands for the object
    };
    for (const auto& p : kPlaces) {
        uint64_t h = 0xcbf29ce484222325ull;
        for (uint64_t at = p.from; at < p.to; at += 4) h = (h ^ word(at)) * 0x100000001b3ull;
        if (h != p.hash) return false;
    }
    return true;
}

}  // namespace nier::use
