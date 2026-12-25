// The game's minimap, taken from the picture it presents, for the second screen (live.cpp). The game draws it at the
// bottom right in a frame with a small square on each corner; what is not opaque there is the scene behind it.
// Coordinates are those of a 1920x1080 picture.
#pragma once

#include <cstdint>
#include <vector>

namespace nier::live {

// The rectangle to copy (nvn_window_grab.h): the frame and a little around it.
constexpr int kGrabX = 1588, kGrabY = 773, kGrabWidth = 284, kGrabHeight = 282;

// Whether the copy (0xAABBGGRR texels, of any scale) shows the minimap's frame.
bool minimap_shown(const uint32_t* texels, int width, int height);

// The map inside the frame, as 0xAARRGGBB (Android's Bitmap). It is square.
std::vector<uint32_t> minimap_inside(const uint32_t* texels, int width, int height, int& side);

}  // namespace nier::live
