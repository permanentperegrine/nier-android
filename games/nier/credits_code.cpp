#include "credits.h"

namespace nier::use {

bool credits_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr struct { uint64_t from, to, hash; } kPlaces[] = {  // FNV-1a over the instructions, as in marker_quest_code.cpp
        {0x827804, 0x827828, 0x9495c374969c3302ull},  // starts them: where the part's number is,
        {0x827880, 0x827888, 0xc6f4a4f74aa11b4cull},  // which it compares,
        {0x82795c, 0x827970, 0x6e63593fdc00bb53ull},  // and the word, set to 1
        {0x8279a0, 0x8279f4, 0x7d0e3351eae17725ull},  // takes them down: the word is 0 again
    };
    for (const auto& p : kPlaces) {
        uint64_t h = 0xcbf29ce484222325ull;
        for (uint64_t at = p.from; at < p.to; at += 4) h = (h ^ word(at)) * 0x100000001b3ull;
        if (h != p.hash) return false;
    }
    return true;
}

}  // namespace nier::use
