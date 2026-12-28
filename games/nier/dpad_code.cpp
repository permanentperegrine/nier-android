#include <algorithm>
#include <iterator>

#include "dpad.h"

namespace nier::dpad {

namespace {

struct Place { uint64_t from, to, hash; };  // FNV-1a over its instructions

template <size_t N>
bool as_expected(const std::function<uint32_t(uint64_t)>& word, const Place (&places)[N]) {
    return std::all_of(std::begin(places), std::end(places), [&](const Place& p) {
        uint64_t h = 0xcbf29ce484222325ull;
        for (uint64_t at = p.from; at < p.to; at += 4) h = (h ^ word(at)) * 0x100000001b3ull;
        return h == p.hash;
    });
}

}  // namespace

bool fire_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr Place kPlaces[] = {
        {0x23ba34, 0x23ba58, 0xf78e9d50b5d09f4full},  // the player's buttons of the last frame are cleared
        {0x23c258, 0x23c2ec, 0x80cd573a84306cadull},  // the call that is hooked, and the first look at the pod's button after it
        {0x567b64, 0x567b70, 0x1e0b58f9ce292ddfull},  // what it calls
        {0x2d9d7c, 0x2d9da0, 0x515b096b2c47457eull},  // the pod's work looks at that button
        {0x2e8690, 0x2e8698, 0xd87defbc8920acadull},  // the game holds it for the player
    };
    return as_expected(word, kPlaces);
}

bool camera_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr Place kPlaces[] = {
        {0x556bd4, 0x556be4, 0xd71c47d2cfcf6623ull},  // the distance to begin with, and its factor
        {0x55729c, 0x5572ac, 0xd40b95719dd0081eull},  // that factor in each frame
        {0x557740, 0x557748, 0xd0791b7da043366aull},  // goes into the distance to reach
        {0x558a08, 0x558a44, 0xf37c79231ef68744ull},  // which is approached by a tenth of the way
    };
    return as_expected(word, kPlaces);
}

}  // namespace nier::dpad
