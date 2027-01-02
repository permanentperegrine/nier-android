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
//
// The game also draws only the pieces of the map that are near the window, and drops one while its ground could still be
// seen on the second screen's wider map. Those seen before are kept in their places as well.
//
// With the game's list of its pause menu's map (map_store.h) those the player has not been near are shown too. The list
// says where they are and of what kind, not how they look, and not whether the game shows that kind. Both are learned from
// the icons that the game draws at places of the list: another of the same kind has the same look. One that the game
// does not draw when its place is well inside the window is not shown, nor a kind of which that is so for most.
#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace nier::live {

struct MapQuad {
    uint64_t picture = 0;
    uint64_t part = 0;  // of which texture, whatever its colours
    float m[6] = {};  // x = m0 u + m1 v + m2, y = m3 u + m4 v + m5
    float left = 0, top = 0, right = 0, bottom = 0;
    float alpha = 1, fade = 1;
    int texture_width = 0, texture_height = 0;
    bool icon = false;  // the objective, a save point, ...: always upright
    // An icon that the game's own code has told of (minimap_marks.h). `move`: from where it is drawn to where it is.
    bool told = false, objective = false;
    float move_x = 0, move_y = 0;
    float radius = 0;   // of an objective that is an area, in the minimap's units
    int quest = -1;
    bool marker = false;  // the one that the player has set (game_marker.h)
    enum Show { kPlain, kFar, kFarArea, kArea, kMarker } show = kPlain;
};

// A piece of a map: where the middle of its coordinates is on the plane of that map.
struct MapPiece {
    uint64_t part = 0;
    double x = 0, y = 0;
    MapQuad look;
    bool plain = false;  // others look the same
};
bool same_ground(const MapPiece& a, const MapPiece& b);
// Whether they are of one map: they have a piece in common, and all of those say the same. What to add to `a`'s places for
// those on `b`'s plane.
bool same_map(const std::vector<MapPiece>& a, const std::vector<MapPiece>& b, double& dx, double& dy);

struct MapMarker {
    double x = 0, y = 0;  // in the world
    uint32_t kind = 0;
    uint64_t id = 0;
};

class MapIcons {
public:
    // Moves the held icons among `marks` to their real places, as kFar (kFarArea: known to be an area), and adds the
    // circles and the icons that the game does not draw now. `maps`: the pieces of the same frame. An icon whose distance is not
    // known yet is put very far away in its direction.
    void place(const std::vector<MapQuad>& maps, std::vector<MapQuad>& marks);
    // The same when the game's own code tells where its icons are: `marks` are those it drew, with what it told of them, and
    // nothing has to be found out. `listed`: how many icons it had lately; when it drew none of them all the same, as the
    // minimap is just coming or going, those from before stay.
    void place_told(const std::vector<MapQuad>& maps, std::vector<MapQuad>& marks, size_t listed);
    struct Objective {
        double x, y, radius;  // on the plane; 0: no area
        int quest;
    };
    const std::vector<Objective>& objectives() const { return objectives_; }  // of the last place_told()
    // The player's own marker: place_told() takes it out, as the minimap's stays as it was while it is away. How it looks, of
    // the size that the game had last; without a picture before the game has shown it.
    const MapQuad& marker_look() const { return marker_look_; }
    // Where something that far from the window's middle in the last frame is on the plane.
    void on_plane(double x, double y, double& to_x, double& to_y) const;
    float faded() const { return faded_; }  // how strong the game drew its icons last, 1: as they should be
    size_t told() const { return told_.size(); }
    void clear();
    // The pieces of this map that are not among `maps`, where they are around the player now: the nearest ones.
    std::vector<MapQuad> rest(const std::vector<MapQuad>& maps) const;
    // The pictures of all pieces that are kept, also of the maps from before.
    std::vector<uint64_t> pictures() const;

    // Those of this map whose places are certain, and the ones kept from earlier starts of the game (map_pieces.h): shown
    // as soon as one of the same map is there.
    std::vector<MapPiece> pieces() const;
    void remember(std::vector<std::vector<MapPiece>> maps) { saved_ = std::move(maps); }
    // Another picture for a piece that the game does not draw now.
    void picture(uint64_t part, uint64_t picture);

    // The game's list, and the world on the plane of the map's pictures: scale * world + left, top. That is known to some
    // metres only; the icons that are at places of the list say the rest.
    void set_markers(const std::vector<MapMarker>& markers, double scale, double left, double top, bool sure = false);
    struct MarkerCounts {
        int listed = 0, agree = 0, shown = 0, kinds = 0, known_kinds = 0, refused = 0;
        double off_x = 0, off_y = 0;  // on the plane
    };
    MarkerCounts markers() const;
    std::vector<uint64_t> kind_pictures() const;
    // The looks learned so far, for the next start of the game (map_looks.h); empty while the places are not lined up. And
    // those from an earlier one, for the kinds that are not known yet.
    std::map<uint32_t, std::vector<MapQuad>> learned() const;
    void teach(const std::map<uint32_t, std::vector<MapQuad>>& looks);

    // The icons and areas with a known place, and the player, on the plane of the map's pictures: for the recordings.
    struct Known {
        double x, y;
        uint64_t part;
        bool area, held, drawn;
    };
    std::vector<Known> known() const;
    double player_x() const { return player_.x; }
    double player_y() const { return player_.y; }
    // Where a place on that plane is from the player, as the game last turned its map, in the minimap's units.
    void from_player(double x, double y, float& to_x, float& to_y) const {
        const double dx = x - player_.x, dy = y - player_.y;
        to_x = float(turn_[0] * dx + turn_[1] * dy), to_y = float(turn_[2] * dx + turn_[3] * dy);
    }

    int held() const { return held_; }    // in the last frame
    int found() const { return found_; }  // those of them with a known place
    int areas() const { return areas_; }  // known
    int kept() const { return kept_; }    // other icons that the game does not draw now
    int near() const { return near_; }    // those of them that the game draws now
    // What the game drew of icons at the edge and circles in the last frame, and what is known of those: for the log.
    std::vector<std::string> report() const;
    // Where the square holds icons whose quads do not touch its edge, how far from it at most, for the log.
    std::vector<double> held_past() const {
        std::vector<double> out;
        for (const auto& [part, past] : held_at_) out.push_back(past);
        return out;
    }
    int gone() const { return gone_; }      // icons forgotten because the game no longer drew them at their place, so far
    int dropped() const { return dropped_; }  // for lack of room
    int clears() const { return clears_; }  // how often all were forgotten: another map

private:
    bool find_player(const std::vector<MapQuad>& maps, const std::vector<MapQuad>& marks);
    std::vector<Objective> objectives_;
    std::vector<std::pair<double, double>> told_at_;  // on the plane, of told_
    std::vector<MapQuad> told_;  // the last ones it drew
    bool is_told_ = false;
    float faded_ = 1;
    MapQuad marker_look_;
    struct Place { double x = 0, y = 0; };
    struct Sight { Place from, way; };  // where the player was, and the direction, of length 1
    struct Icon {
        uint64_t part = 0;
        Place at;            // the icon's place, if known
        bool known = false, area = false, held = false;
        bool pins = false;   // has been held: always there while its objective is
        bool sure = false;   // that it was: any icon is at the square's edge for a frame or two on its way out or in
        bool guess = false;  // `at` is only where the square held it when it came
        bool twice = false;  // another one turned out to be the same
        bool moves = false;  // seen at different places
        Place first;         // seen here
        int own = 0;         // in how many frames the square held it: from kOwn on it is certainly the game's sign for this place
        MapQuad sign;        // as it was held; of an area shown also where the game leaves it out
        bool here = false;   // the game drew the icon, in this frame
        bool within = false; // of an area: the player is in its circle
        Place rest;          // when it was last clearly not at the square's edge, or first seen there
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
    std::map<uint64_t, MapQuad> looks_;  // of the pieces with a picture
    std::vector<Icon> icons_;
    // The maps from before, the last one at the end: the player comes back from a building, or the game loads.
    struct Area {
        std::map<uint64_t, Place> pieces;
        std::map<uint64_t, MapQuad> looks;
        std::vector<Icon> icons;
    };
    std::vector<Area> before_;
    std::vector<std::vector<MapPiece>> saved_;
    struct Seen { int right = 0, wrong = 0; };  // frames: at its place, elsewhere
    std::map<uint64_t, Seen> seen_;
    std::set<uint64_t> drawn_;  // in the last frame
    void join();
    // Icons near the square's edge in the last frame: how far past it, where along it, which side, for how many frames so.
    struct Edge {
        uint64_t part;
        double past, along;
        int side, same;
    };
    std::vector<Edge> edges_;
    std::vector<MapQuad> raw_;  // report()
    float turn_[4] = {};
    std::map<uint64_t, double> held_at_;  // by part, those held near the edge and not at it: how far from it at most
    Place player_;
    int frames_ = 0;  // in this area
    int held_ = 0, found_ = 0, areas_ = 0, near_ = 0, kept_ = 0;
    int joins_ = 0;  // frames
    int gone_ = 0, clears_ = 0, dropped_ = 0;

    struct Marker {
        Place at;  // on the plane
        uint32_t kind;
        uint64_t id;
        bool covered;  // an icon that is kept is there
    };
    struct Kind {
        std::vector<MapQuad> look;  // around its place, on the screen
        bool taught = false;        // the look is from an earlier start
        std::map<uint64_t, bool> drawn;  // those that were inside the window: whether the game drew them
        bool shown() const;
    };
    void look_at_markers(const std::vector<MapQuad>& marks, const float* m);
    void add_markers(std::vector<MapQuad>& more, const float* m);
    bool icon_at(Place at) const;
    std::vector<Marker> markers_;
    std::map<uint32_t, Kind> kinds_;
    std::map<uint64_t, int> absent_;  // frames
    bool aligned_ = false, sure_ = false;
    Place shift_;
    int agree_ = 0, marked_ = 0;
};

}  // namespace nier::live
