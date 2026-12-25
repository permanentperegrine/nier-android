#include "live_map.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace nier::live {

namespace {

struct Picture {
    const uint32_t* texels;
    int width, height;

    int column(double x) const { return std::clamp(int((x - kGrabX) * width / kGrabWidth), 0, width - 1); }
    int row(double y) const { return std::clamp(int((y - kGrabY) * height / kGrabHeight), 0, height - 1); }
    uint32_t at(int x, int y) const {
        return texels[std::clamp(y, 0, height - 1) * width + std::clamp(x, 0, width - 1)];
    }
};

int channel(uint32_t t, int k) { return int(t >> (8 * k) & 0xff); }
int light(uint32_t t) { return (channel(t, 0) + channel(t, 1) + channel(t, 2)) / 3; }

// The corners' squares are opaque, always of one colour.
bool corner(const Picture& p, double x, double y) {
    static const int kColour[3] = {217, 212, 190};
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const uint32_t t = p.at(p.column(x) + dx, p.row(y) + dy);
            bool same = true;
            for (int k = 0; k < 3; k++) same &= std::abs(channel(t, k) - kColour[k]) <= 12;
            if (same) return true;
        }
    return false;
}

}  // namespace

bool minimap_shown(const uint32_t* texels, int width, int height) {
    if (width < 100 || height < 100) return false;
    const Picture p{texels, width, height};
    const double left = 1597.5, right = 1857.5, top = 783.5, bottom = 1043.5;
    if (!corner(p, left, top) || !corner(p, right, top) || !corner(p, left, bottom) || !corner(p, right, bottom))
        return false;
    // The menus' paper has nearly the corners' colour, so the frame's line (half transparent) must show too, next to
    // the gap between it and the map. Behind a side of the frame the scene can be as light as the line is.
    int seen = 0, total = 0;
    for (double k = 12; k < 250; k += 6, total += 4) {
        const uint32_t pairs[4][2] = {
            {p.at(p.column(1600.5), p.row(top + k)), p.at(p.column(1603.8), p.row(top + k))},
            {p.at(p.column(1855.5), p.row(top + k)), p.at(p.column(1851.2), p.row(top + k))},
            {p.at(p.column(left + k), p.row(785.6)), p.at(p.column(left + k), p.row(789.2))},
            {p.at(p.column(left + k), p.row(1040.9)), p.at(p.column(left + k), p.row(1036.8))},
        };
        for (const auto& [line, gap] : pairs) seen += std::abs(light(line) - light(gap)) >= 6;
    }
    return seen * 5 >= total * 2;
}

std::vector<uint32_t> minimap_inside(const uint32_t* texels, int width, int height, int& side) {
    const double sx = double(width) / kGrabWidth, sy = double(height) / kGrabHeight;
    const int x0 = int(std::ceil((1607 - kGrabX) * sx)), y0 = int(std::ceil((792 - kGrabY) * sy));
    side = int(std::min(242 * sx, 242 * sy));
    std::vector<uint32_t> out(size_t(side) * side);
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            const uint32_t t = texels[(y0 + y) * width + x0 + x];
            out[size_t(y) * side + x] = 0xff000000u | (t & 0xff) << 16 | (t & 0xff00) | (t >> 16 & 0xff);
        }
    return out;
}

}  // namespace nier::live
