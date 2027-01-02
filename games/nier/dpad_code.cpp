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
        {0x56668c, 0x5666c0, 0xd4ba98061bf031d3ull},  // behind the player: the distance comes in s0
        {0x566ac0, 0x566ac8, 0xd217fe2cefa75282ull},  // and is the one to reach
        {0x566bd4, 0x566bd8, 0xb08643cd16ef6344ull},  // the one reached
        {0x567368, 0x567398, 0x40f8d454c1322bf6ull},  // the same with a locked target
        {0x567734, 0x56773c, 0xd217fe2cefa75282ull},
        {0x567840, 0x567844, 0xb085e3cd16eec024ull},
        {0x5584a4, 0x5584c0, 0x18ca26abb52a8c4dull},  // the calls below
        {0x558a30, 0x558a44, 0xe4e8ecc50f7a1c80ull},
        {0x55bdec, 0x55be04, 0xc2f1f5749f2c8782ull},
        {0x55c38c, 0x55c3a8, 0xc98fe37d6dd1a5cbull},
        {0x5604b4, 0x5604d0, 0x5c99d16022a6a669ull},
        {0x560998, 0x5609b8, 0x28423532ca1f05b7ull},
        {0x5613e8, 0x561404, 0x34cd5eabdfdd6350ull},
        {0x561a08, 0x561a20, 0xc81f62464b702a4bull},
        {0x56277c, 0x562798, 0x852addb486d21e27ull},
    };
    return as_expected(word, kPlaces);
}

bool own_distance(uint64_t back) {
    static constexpr uint64_t kBacks[] = {
        0x5584c0, 0x558a44,                                                    // the usual camera, without and with a target
        0x55be04, 0x55c3a8, 0x5604d0, 0x5609b8, 0x561404, 0x561a20, 0x562798,  // others that follow the player
    };
    return std::ranges::find(kBacks, back) != std::end(kBacks);
}

}  // namespace nier::dpad
