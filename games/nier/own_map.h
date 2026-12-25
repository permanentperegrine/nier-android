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

struct MapQuad {
    uint64_t picture = 0;
    uint64_t part = 0;  // of which texture, whatever its colours
    float m[6] = {};  // x = m0 u + m1 v + m2, y = m3 u + m4 v + m5
    float left = 0, top = 0, right = 0, bottom = 0;
    float alpha = 1, fade = 1;
    int texture_width = 0, texture_height = 0;
    bool icon = false;  // the objective, a save point, ...: always upright
    bool far = false;   // an icon that the game holds inside its window, at its real place (map_icons.h)
};

class OwnMap {
public:
    // A frame of the game: the quads its minimap drew, in order (none while it is hidden), and the 3D camera's view
    // matrix (three rows of four; null when no 3D was drawn). `border`: the minimap's own was drawn (not so in a menu).
    void take(const std::vector<MapQuad>& quads, const float* view, uint64_t now_ns, bool border = true);

    // What to draw, in order, around 0, 0. Empty until the game has shown a map, and in a place without one: the minimap
    // is there with nothing in it, or the camera goes on for some way (kAway) while there is none. A map that is hidden
    // because the player stands still comes back as soon as they walk.
    std::vector<MapQuad> now() const;

    bool live() const { return live_; }        // the last frame's own, not kept ones
    const MapIcons& icons() const { return icons_; }
    bool turns() const { return follows_; }    // the map is known to turn with the camera
    // Else a mark, around its own middle. The open world's map is of many pieces that are around theirs too, so the size
    // tells: marks are up to some 190 wide.
    static bool is_map(const MapQuad& q) { return !q.icon && q.right - q.left >= 256 && q.bottom - q.top >= 256; }

private:
    void learn(float map, float camera, bool elsewhere);
    void travel(const float* view);
    void leave();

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

}  // namespace nier::live
