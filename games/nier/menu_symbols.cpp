#include "menu_symbols.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "nvn/nvn_astc.h"
#include "nvn/nvn_tiling.h"

namespace nier::live {

namespace {

constexpr int kBlock = 6, kBlockBytes = 16;

// Left and top of each in the texture, from a recording of the menu's draws.
constexpr int kPlaces[kSymbols][2] = {{972, 612}, {560, 968}, {604, 924}, {736, 544}, {656, 872}};

// One symbol's texels, from the texture's blocks row by row. False: they are not of this format.
bool cut(const std::vector<uint8_t>& blocks, int left, int top, std::vector<uint32_t>& out) {
    constexpr int kAcross = (int(kSheetSide) + kBlock - 1) / kBlock;
    out.assign(size_t(kSymbolSide) * kSymbolSide, 0);
    for (int by = top / kBlock; by * kBlock < top + kSymbolSide; by++)
        for (int bx = left / kBlock; bx * kBlock < left + kSymbolSide; bx++) {
            uint8_t texels[kBlock * kBlock * 4];
            if (!nx::nvn::astc_decode_block(&blocks[(size_t(by) * kAcross + bx) * kBlockBytes], kBlock, kBlock, false, texels)) return false;
            for (int k = 0; k < kBlock * kBlock; k++) {
                const int x = bx * kBlock + k % kBlock - left, y = by * kBlock + k / kBlock - top;
                if (x < 0 || y < 0 || x >= kSymbolSide || y >= kSymbolSide) continue;
                const uint8_t* t = texels + 4 * k;
                out[size_t(y) * kSymbolSide + x] = uint32_t(t[0]) | uint32_t(t[1]) << 8 | uint32_t(t[2]) << 16 | uint32_t(t[3]) << 24;
            }
        }
    return true;
}

struct Look {
    int ink = 0, edge = 0, uneven = 0;  // percent: of all texels, of the outermost ones, and how much of it the other half does not mirror
    // Each stands free in its place, and its halves are nearly the same.
    bool symbol() const { return ink >= 4 && ink <= 60 && edge <= 15 && uneven <= 50; }
};
Look look_at(const LogoPicture& p) {
    int ink = 0, edge = 0, off = 0;
    for (int y = 0; y < kSymbolSide; y++)
        for (int x = 0; x < kSymbolSide; x++) {
            const int v = p.ink[size_t(y) * kSymbolSide + x], other = p.ink[size_t(y) * kSymbolSide + kSymbolSide - 1 - x];
            ink += v, off += std::abs(v - other);
            if (x == 0 || y == 0 || x == kSymbolSide - 1 || y == kSymbolSide - 1) edge += v;
        }
    return {ink * 100 / (255 * kSymbolSide * kSymbolSide), edge * 100 / (255 * 4 * (kSymbolSide - 1)), off * 100 / std::max(1, 2 * ink)};
}

}  // namespace

LogoPicture menu_symbols(const std::vector<uint8_t>& tiled, uint32_t gobs, std::string& why) {
    why.clear();
    std::vector<uint8_t> blocks;
    if (nx::nvn::deswizzle_texture(tiled.data(), tiled.size(), kSheetSide, kSheetSide, 1, 1, kBlock, kBlock, kBlockBytes, blocks, gobs).empty()) {
        why = "too short: " + std::to_string(tiled.size()) + " bytes, blocks of " + std::to_string(gobs);
        return {};
    }
    LogoPicture all{kSymbols * kSymbolSide, kSymbolSide, std::vector<uint8_t>(size_t(kSymbols) * kSymbolSide * kSymbolSide)};
    bool good = true;
    for (int k = 0; k < kSymbols; k++) {
        std::vector<uint32_t> texels;
        if (!cut(blocks, kPlaces[k][0], kPlaces[k][1], texels)) {
            why += " unreadable";
            good = false;
            continue;
        }
        const LogoPicture one = logo_picture(texels.data(), kSymbolSide, kSymbolSide);
        const Look look = look_at(one);
        char s[48];
        std::snprintf(s, sizeof s, " %d/%d/%d", look.ink, look.edge, look.uneven);
        why += s;
        good &= look.symbol();
        for (int y = 0; y < kSymbolSide; y++)
            std::copy_n(&one.ink[size_t(y) * kSymbolSide], kSymbolSide, &all.ink[size_t(y) * all.width + size_t(k) * kSymbolSide]);
    }
    if (!good) return {};
    return all;
}

}  // namespace nier::live
