// The second screen's own map (live.cpp): the area's map pictures, the player and the other marks where the game's
// minimap last placed them, kept and turned with the camera while the game does not draw its own. The game hides its
// minimap while the player stands still, and draws it again as soon as they move.
//
// Units are the minimap's: its window is kMapSide wide around kMapX, kMapY of a 1600x900 screen, and one unit is one
// texel of most maps.
#pragma once

#include <cstdint>
#include <vector>

namespace nier::live {

constexpr float kMapX = 1440, kMapY = 760, kMapSide = 228;

struct MapQuad {
    uint64_t picture = 0;
    float m[6] = {};  // x = m0 u + m1 v + m2, y = m3 u + m4 v + m5
    float left = 0, top = 0, right = 0, bottom = 0;
    float alpha = 1, fade = 1;
    int texture_width = 0, texture_height = 0;
    bool icon = false;  // the objective, a save point, ...: always upright
};

class OwnMap {
public:
    // A frame of the game: the quads its minimap drew, in order (none while it is hidden), and the 3D camera's view
    // matrix (three rows of four; null when no 3D was drawn).
    void take(const std::vector<MapQuad>& quads, const float* view, uint64_t now_ns);

    // What to draw, in order, around 0, 0. Empty until the game has shown a map.
    std::vector<MapQuad> now() const;

    bool live() const { return live_; }        // the last frame's own, not kept ones
    bool turns() const { return follows_; }    // the map is known to turn with the camera
    // Else a mark, around its own middle. The open world's map is of many pieces that are around theirs too, so the size
    // tells: marks are up to some 190 wide.
    static bool is_map(const MapQuad& q) { return !q.icon && q.right - q.left >= 256 && q.bottom - q.top >= 256; }

private:
    void learn(float map, float camera, bool elsewhere);

    std::vector<MapQuad> maps_, marks_;
    bool live_ = false, follows_ = false, has_camera_ = false;
    float camera_ = 0, taken_camera_ = 0;  // now, and with the last own map
    float player_x_ = kMapX, player_y_ = kMapY;
    uint64_t bare_since_ = 0;  // the minimap is there, without a map
    bool decided_ = false, anchored_ = false;  // learn()
    float anchor_map_ = 0, anchor_camera_ = 0;
};

}  // namespace nier::live
