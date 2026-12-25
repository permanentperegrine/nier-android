// The YoRHa emblem and lettering as the game draws them on its loading screen, for the second screen's own (SecondScreen
// Logo). None of it is in this repository: it is put together on the device from the pictures the game places there, and
// known by where its ink is.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace nier::live {

// Of the emblem and the lettering on the loading screen, in the 2D layer's 1600x900 units (measured on a screenshot).
constexpr float kLogoLeft = 412, kLogoTop = 322, kLogoRight = 1150, kLogoBottom = 554;

// Whether a quad with this box on the screen (left, top, right, bottom) can be the logo or a part of it.
bool logo_spot(const float box[4]);

struct LogoPicture {
    int width = 0, height = 0;
    std::vector<uint8_t> ink;  // 0..255, row by row
};
// From 0xAABBGGRR texels: their alpha, or when all are opaque how far each is from the corners' colour; the most is 255.
LogoPicture logo_picture(const uint32_t* texels, int width, int height);

struct LogoPiece {
    std::shared_ptr<const LogoPicture> picture;
    float m[6] = {};  // x = m0 u + m1 v + m2, y = m3 u + m4 v + m5
    float left = 0, top = 0, right = 0, bottom = 0;
};

// The logo from the pieces of one frame, cut to its ink; those that are not of it are left out. Empty when what is left
// is not the logo.
LogoPicture find_logo(const std::vector<LogoPiece>& pieces);

// The logo out of a texture that holds it, in one or with the emblem and the lettering apart, among other things and of any
// size: found by their proportions. Empty when it is not there.
LogoPicture logo_in_texture(const LogoPicture& texture);

}  // namespace nier::live
