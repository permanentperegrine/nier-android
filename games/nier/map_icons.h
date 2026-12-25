// Where the minimap's icons really are (own_map.h). The game keeps the objective's inside its small window: when the
// objective is farther away, its icon is moved along the line from the player to it until it touches a square inside the
// window. So such an icon tells the direction, to a small part of a degree, and the directions from two places cross
// where the objective is: known after the player's first steps, and exactly once the window reaches it.
//
// Some objectives are areas. When one is near, the game draws its circle, three quads at its real place, and no icon once
// its middle is inside the square. Farther away there is only the icon, as for the others. A circle that has been there
// is kept, and shown with its icon.
//
// All other icons are only drawn inside the window, faint near its border. They are kept where they were, until the place
// has been well inside the window for a while without them.
#pragma once

#include <cstdint>
#include <map>
#include <vector>

namespace nier::live {

struct MapQuad;

class MapIcons {
public:
    // Moves the held icons among `marks` to their real places, as kFar (kFarArea: known to be an area), and adds the
    // circles and the icons that the game does not draw now. `maps`: the pieces of the same frame. An icon whose distance is not
    // known yet is put very far away in its direction.
    void place(const std::vector<MapQuad>& maps, std::vector<MapQuad>& marks);
    void clear();

    // The icons and areas with a known place, and the player, on the plane of the map's pictures: for the recordings.
    struct Known {
        double x, y;
        uint64_t part;
        bool area, held, drawn;
    };
    std::vector<Known> known() const;
    double player_x() const { return player_.x; }
    double player_y() const { return player_.y; }

    int held() const { return held_; }    // in the last frame
    int found() const { return found_; }  // those of them with a known place
    int areas() const { return areas_; }  // known
    int kept() const { return kept_; }    // other icons that the game does not draw now
    int near() const { return near_; }    // those of them that the game draws now
    int gone() const { return gone_; }      // icons forgotten because the game no longer drew them at their place, so far
    int clears() const { return clears_; }  // how often all were forgotten: another map

private:
    struct Place { double x = 0, y = 0; };
    struct Sight { Place from, way; };  // where the player was, and the direction, of length 1
    struct Icon {
        uint64_t part = 0;
        Place at;            // the icon's place, if known
        bool known = false, area = false, held = false;
        bool pins = false;   // has been held: always there while its objective is
        bool moves = false;  // seen at different places
        Place first;         // seen here
        Place way;           // from the player to it, in the last frame that had it
        double half = 0;     // its size
        std::vector<Sight> sights;
        int missing = 0, seen = 0;  // frames
        std::vector<MapQuad> circle;  // an area's quads for a map of the size of its pictures that is not turned
        bool drawn = false;           // by the game, in this frame
        std::vector<MapQuad> look;    // one: how it was drawn last, as clear as ever
    };
    bool cross(Icon& icon) const;

    // One flat plane for all pieces of the area's map, in the units of its pictures: where the middle of each piece's
    // coordinates is on it.
    std::map<uint64_t, Place> pieces_;
    std::vector<Icon> icons_;
    Place player_;
    int frames_ = 0;  // in this area
    int held_ = 0, found_ = 0, areas_ = 0, near_ = 0, kept_ = 0;
    int gone_ = 0, clears_ = 0;
};

}  // namespace nier::live
