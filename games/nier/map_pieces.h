// The pieces of the game's maps that the second screen has shown (map_icons.h), kept in a folder of the app from one start
// of the game to the next: the game draws only those around the player. Made on the device from what the game drew there.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "map_icons.h"

namespace nier::live {

struct PiecePicture {
    int width = 0, height = 0;
    std::vector<uint32_t> texels;
};

// Half as wide and high: the maps are of plain cells that are many texels wide, and all of the world is in view at once.
PiecePicture half_picture(const uint32_t* texels, int width, int height);
// Of one colour, or nearly: there are many like it, so it does not tell where the player is.
bool is_plain(const PiecePicture& p);

class MapPieces {
public:
    explicit MapPieces(std::string folder) : folder_(std::move(folder)) {}
    bool load();                      // false when there are none
    bool save() const;                // where they are, not their pictures
    uint64_t add(const PiecePicture& p) const;  // written; its name, 0 when that did not work
    bool read(uint64_t name, PiecePicture& out) const;

    // The pieces of one map, with the names of their pictures: those that are new go to the ones kept of the same map.
    // Whether anything changed.
    bool take(const std::vector<MapPiece>& pieces);
    const std::vector<std::vector<MapPiece>>& maps() const { return maps_; }
    const MapPiece* find(uint64_t part) const;
    size_t count() const;

private:
    std::string file(uint64_t name) const;
    std::string folder_;
    std::vector<std::vector<MapPiece>> maps_;
};

}  // namespace nier::live
