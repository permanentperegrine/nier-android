// How the map's kinds of icons look (map_icons.h), kept in a file of the app from one start of the game to the next: the
// game only shows a kind's icon when the player is near one. Made on the device from what the game drew there.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "map_icons.h"

namespace nier::live {

struct LookPicture {
    int width = 0, height = 0;
    std::vector<uint32_t> texels;
};
struct MapLooks {
    std::map<uint32_t, std::vector<MapQuad>> kinds;
    std::map<uint64_t, LookPicture> pictures;  // of those quads
};

// The pictures get names of their own: the game's are only good while it runs.
bool save_looks(const std::string& path, const MapLooks& looks);
// False, and nothing in `out`, when there is no such file or it is not whole.
bool load_looks(const std::string& path, MapLooks& out);

}  // namespace nier::live
