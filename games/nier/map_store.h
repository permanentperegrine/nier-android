// The game's own list of what its pause menu's map shows (live.cpp), all of the area's icons whether or not the player
// has been near them. It keeps eight lists of up to 150 entries, one for each kind of the map's list of icons.
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace nier::live {

// Where it is, as offsets in the game's main module: read out of the map's code, not fixed, and only when that code is
// what is expected there. `word(offset)` is one of its instructions, 0 outside.
struct MapStore {
    uint64_t lists = 0, flags = 0, options = 0;  // of the pointers to them
};
bool find_map_store(const std::function<uint32_t(uint64_t)>& word, MapStore& out, const char*& why);

constexpr int kStoreLists = 8, kStoreEntries = 150;
constexpr uint32_t kStoreOffsets[kStoreLists] = {0, 0x1c40, 0x3880, 0x54c0, 0x7100, 0x8d40, 0xa980, 0xc5c0};
constexpr uint32_t kStoreSize = 0xe200;
// Which kinds the player has taken off the map, as bits from the top, and each list's bit; -1 when it has none.
constexpr uint32_t kOptionsAt = 0x38964;
constexpr int kOptionOf[kStoreLists] = {2, 4, 5, 6, 9, 8, 7, -1};

struct StoredMarker {
    float x = 0, y = 0, z = 0;
    int list = 0;
    uint32_t words[12] = {};  // the entry as it is
    // What the entry is, in what the game may treat differently: its list, and which of its numbers are set to what.
    uint32_t kind() const;
    uint64_t id() const;  // of this one
};

// The entries that the map shows in this world, `other` being the game's mark for the second one, `hidden` the player's options. False when the memory at
// `address` (kStoreSize bytes in `data`) is not such lists.
bool read_map_store(uint64_t address, const uint8_t* data, bool other, uint32_t hidden, std::vector<StoredMarker>& out);

}  // namespace nier::live
