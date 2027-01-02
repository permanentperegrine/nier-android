// The pictures a game's 2D layer places on the screen, for drawing them again elsewhere: a second display that shows a
// map of its own (games/nier/own_map.h). The draws of two fragment shaders are watched: one draws one quad
// at a time, the other any number of them at once (icons, each with its own corners). Where each quad is
// goes to `frame` with every present, and what it looks like (the texture through the game's own shader, unclipped and
// unfaded) to `picture`, once.
//
// The vertex shader is taken to be NieR's 2D one: positions in attribute 0, uniform block 1 with the quad's matrix in
// its first two rows and two colours in rows 4 and 5 (the second one's alpha is the fade of the whole element), and a
// screen of 1600x900 units.
#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace nx::nvn {

struct UiQuad {
    uint64_t picture = 0;         // UiPicture::id
    uint64_t part = 0;            // the part of the texture, in whatever colours
    float m[6] = {};              // x = m0 u + m1 v + m2, y = m3 u + m4 v + m5, in the screen's units
    float left = 0, top = 0, right = 0, bottom = 0;  // its corners before that
    float alpha = 1, fade = 1;    // alpha without the fade, and the fade
    bool masked = false;          // in UiFrame::spot: the picture is of the mask over the quad's place, and made anew often
    int texture_width = 0, texture_height = 0;
    bool icon = false;  // from a draw of icons_fs
    bool own = false;   // that UiQuadWatch::own_icons said yes to
};
struct UiFrame {
    std::vector<UiQuad> quads;  // in the order they are drawn
    std::vector<UiQuad> spot;   // UiQuadWatch::spot_wanted: those with a picture only, `fade` and `alpha` not set
    bool has_border = false;  // UiQuadWatch::border was drawn
    bool has_view = false;
    float view[12] = {};  // the 3D camera's: rows right, up, back, each with its translation
};
struct UiPicture {
    uint64_t id = 0;
    int width = 0, height = 0;
    std::vector<uint32_t> texels;  // 0xAABBGGRR, alpha not multiplied in
};
// An element that is drawn somewhere else on the screen than the game puts it: all of its draws, text too, have the same
// depth in their matrix, which nothing else has.
struct UiMove {
    std::string vs[2];           // its vertex shaders
    float depth = 0;             // the matrix's third row, last column
    float top = 0, bottom = 0;   // moved only while the matrix's y is between these
    float down = 0;              // by how much
    // `matrix`: the first three rows of uniform block 1.
    float by(const float matrix[12]) const {
        return std::fabs(matrix[11] - depth) < 0.001f && matrix[7] > top && matrix[7] < bottom ? down : 0.0f;
    }
};
struct UiQuadWatch {
    std::string vs, fs, icons_fs;  // the quads' shaders (ShaderInfo::hash)
    float icons_area[4] = {0, 0, 1600, 900};  // left, top, right, bottom: icons with their middle elsewhere are left out
    // When set: whether the quads of a draw of icons_fs, with their middles there, are this element's wherever they are; icons_area
    // is for the others.
    std::function<bool(const std::vector<std::array<float, 2>>& middles)> own_icons;
    std::string view_vs, view_fs;  // a draw of every 3D frame whose vertex uniform block 0 starts with the view matrix
    std::function<bool()> wanted;  // false costs nothing
    // The element that the quads are in: its border, of nine quads and a mark at each corner, comes first. It is left out of
    // the game's picture while `hidden` says so. Everything else on the screen stays, and so do the calls below.
    std::string border_fs[2];
    float border[4] = {};  // left, top, right, bottom
    std::function<bool()> hidden;
    UiMove move;  // while `hidden` says so
    // Any fragment shader's quads, while wanted, whose box on the screen (left, top, right, bottom) `spot` says yes to: for
    // finding one picture of which only the place is known. Their pictures are taken whatever their fade is. A quad that is
    // cut out by a mask the GPU has drawn gives that mask instead (its alpha), as it is on the screen: such an element is
    // often one plain colour, and all of its shape is in the mask.
    std::function<bool()> spot_wanted;
    std::function<bool(const float box[4])> spot;
    std::function<void(UiPicture&&)> spot_picture;
    // The whole texture of this size and format that such a quad is drawn from, as it is in the game's memory (tiled, `gobs`: its
    // block height, 0: the default): for finding pictures in it that are not drawn now. Each once in a while, while wanted.
    std::function<bool()> sheet_wanted;
    uint32_t sheet_side = 0, sheet_format = 0;
    std::function<void(const uint8_t* tiled, uint64_t size, uint32_t gobs)> sheet;
    // On the thread that replays the game's commands.
    std::function<void(const UiFrame&)> frame;
    std::function<void(UiPicture&&)> picture;
};
// What became of the watched draws since the last call, for a log line.
struct UiQuadCounts {
    uint32_t draws = 0, quads = 0, other_shape = 0, other_space = 0, no_texture = 0, no_picture = 0, full = 0;
    size_t pictures = 0;
    uint64_t spent_ns = 0;  // on the watched element's draws, by the thread that replays them
    bool failed = false;
};
UiQuadCounts take_ui_quad_counts();  // on the replay's thread
void set_ui_quad_watch(UiQuadWatch watch);  // once, from any thread
void forget_ui_picture(uint64_t id);        // made again when it is drawn again

}  // namespace nx::nvn
