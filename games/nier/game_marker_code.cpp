#include "game_marker.h"

namespace nier::use {

bool game_marker_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr struct { uint64_t from, to, hash; } kPlaces[] = {  // FNV-1a over the instructions, as in marker_quest_code.cpp
        {0x61abf8, 0x61ac60, 0x86f315513ade0deaull},  // the ground below the cursor
        {0x61ad60, 0x61aec8, 0xf5484f98c62b1cf4ull},  // sets the marker; removes it
        {0x618998, 0x618ab0, 0x19ffe0e02077a5dfull},  // which the game does itself near it
        {0x619768, 0x619774, 0x289da3a1472e70b7ull},  // where it is kept
        {0x808624, 0x808634, 0x05d7690329460f24ull},  // the menu's calls and sounds
        {0x808780, 0x8087c8, 0xb40fa9f34d95c282ull},
        {0x808894, 0x8088a4, 0x992b63dad9f10eacull},
    };
    for (const auto& p : kPlaces) {
        uint64_t h = 0xcbf29ce484222325ull;
        for (uint64_t at = p.from; at < p.to; at += 4) h = (h ^ word(at)) * 0x100000001b3ull;
        if (h != p.hash) return false;
    }
    return true;
}

}  // namespace nier::use
