// The second screen's own map (live.cpp): the area's map pictures, the player and the other marks where the game's
// minimap last placed them, kept and turned with the camera while the game does not draw its own. The game hides its
// minimap while the player stands still, and draws it again as soon as they move.
//
// Units are the minimap's: its window is kMapSide wide around kMapX, kMapY of a 1600x900 screen, and one unit is one
// texel of most maps.
#pragma once

#include <cstdint>
#include <vector>

#include "map_icons.h"

namespace nier::live {

constexpr float kMapX = 1440, kMapY = 760, kMapSide = 228;

constexpr float kAway = 40;  // of the game's units (metres); the camera circles the player within some 8 of them

class OwnMap {
public:
    // A frame of the game: the quads its minimap drew, in order (none while it is hidden), and the 3D camera's view
    // matrix (three rows of four; null when no 3D was drawn). `border`: the minimap's own was drawn (not so in a menu).
    // `listed`: MapIcons::place_told(), -1: MapIcons::place().
    void take(const std::vector<MapQuad>& quads, const float* view, uint64_t now_ns, bool border = true, int listed = -1);

    // What to draw, in order, around 0, 0. Empty until the game has shown a map, and in a place without one: the minimap
    // is there with nothing in it, or the camera goes on for some way (kAway) while there is none. A map that is hidden
    // because the player stands still comes back as soon as they walk.
    std::vector<MapQuad> now() const;
    // Where a place on the plane of the map's pictures (map_icons.h) is among those of now().
    void place(double x, double y, float& to_x, float& to_y) const;

    void unplace(float x, float y, double& to_x, double& to_y) const;  // the other way

    bool live() const { return live_; }        // the last frame's own, not kept ones
    const MapIcons& icons() const { return icons_; }
    void teach(const std::map<uint32_t, std::vector<MapQuad>>& looks) { icons_.teach(looks); }
    void set_markers(const std::vector<MapMarker>& markers, double scale, double left, double top, bool sure = false) { icons_.set_markers(markers, scale, left, top, sure); }
    void remember(std::vector<std::vector<MapPiece>> maps) { icons_.remember(std::move(maps)); }
    void piece_picture(uint64_t part, uint64_t picture) { icons_.picture(part, picture); }
    bool turns() const { return follows_; }    // the map is known to turn with the camera
    // Else a mark, around its own middle. The open world's map is of many pieces that are around theirs too, so the size
    // tells: marks are up to some 190 wide.
    static bool is_map(const MapQuad& q) { return !q.icon && q.right - q.left >= 256 && q.bottom - q.top >= 256; }

private:
    void learn(float map, float camera, bool elsewhere);
    void travel(const float* view);
    void leave();
    float turned() const;

    std::vector<MapQuad> maps_, marks_;
    MapIcons icons_;
    bool live_ = false, follows_ = false, has_camera_ = false;
    float camera_ = 0, taken_camera_ = 0;  // now, and with the last own map
    bool tracked_ = false;  // travel(): where the camera was with the last map, or after its last jump, and just now
    float from_[3] = {}, last_[3] = {};
    float player_x_ = kMapX, player_y_ = kMapY;
    uint64_t bare_since_ = 0;  // the minimap is there, without a map
    bool decided_ = false, anchored_ = false;  // learn()
    float anchor_map_ = 0, anchor_camera_ = 0;
};

// Whether they look the same on the panel: nothing moved by a tenth of its pixels or more.
bool same_map_picture(const std::vector<MapQuad>& a, const std::vector<MapQuad>& b);

}  // namespace nier::live
