// Where the minimap's icons really are (own_map.h). The game keeps the objective's inside its small window: when the
// objective is farther away, its icon is moved along the line from the player to it until it touches a square inside the
// window. So such an icon tells the direction, to a small part of a degree, and the directions from two places cross
// where the objective is: known after the player's first steps, and exactly once the window reaches it.
//
// Some objectives are areas. The game shows their icon only while it is held at the square, and none when the area's
// middle is inside: then the place is where the icon was last, and it is kept until it is outside again.
#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace nier::live {

struct MapQuad;

class MapIcons {
public:
    // Moves the held icons among `marks` to their real places, as kFar (kFarArea: known to be an area), and puts the areas
    // near the player before the marks, as kArea. `maps`: the pieces of the same frame. An icon whose distance is not
    // known yet is put very far away in its direction.
    void place(const std::vector<MapQuad>& maps, std::vector<MapQuad>& marks);
    void clear() { pieces_.clear(), icons_.clear(), frames_ = 0; }

    int held() const { return held_; }    // in the last frame
    int found() const { return found_; }  // those of them with a known place
    int areas() const { return areas_; }  // shown as such
    int near() const { return near_; }    // those of them without an icon of the game's: it draws them in another way

private:
    struct Place { double x = 0, y = 0; };
    struct Sight { Place from, way; };  // where the player was, and the direction, of length 1
    struct Icon {
        uint64_t part = 0;
        Place at;            // the icon's place, if known
        bool known = false, area = false, held = false;
        Place way;           // from the player to it, in the last frame that had it
        double half = 0;     // its size
        std::vector<Sight> sights;
        int missing = 0, seen = 0;  // frames
    };
    bool cross(Icon& icon) const;

    // One flat plane for all pieces of the area's map, in the units of its pictures: where the middle of each piece's
    // coordinates is on it.
    std::map<uint64_t, Place> pieces_;
    std::vector<Icon> icons_;
    int frames_ = 0;  // in this area
    int held_ = 0, found_ = 0, areas_ = 0, near_ = 0;
};

}  // namespace nier::live
