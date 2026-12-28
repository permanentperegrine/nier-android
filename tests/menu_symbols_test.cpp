// games/nier/menu_symbols.cpp on a made-up texture, tiled as the console has them (none of the game's art is here):
//   g++ -std=c++20 -O2 -Igames/nier -Iruntime/src tests/menu_symbols_test.cpp games/nier/menu_symbols.cpp games/nier/logo.cpp
//       runtime/src/nvn/nvn_astc.cpp runtime/src/nvn/nvn_tiling.cpp -o /tmp/menu_symbols_test && /tmp/menu_symbols_test
#include <cmath>
#include <cstdio>
#include <cstring>

#include "menu_symbols.h"
#include "nvn/nvn_tiling.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

static bool diamond(float x, float y, float left, float top) { return std::fabs(x - left - 15) + std::fabs(y - top - 15) < 11; }

// Where the menu's are, and other things close to them.
static bool sheet(float x, float y) {
    const float places[5][2] = {{972, 612}, {560, 968}, {604, 924}, {736, 544}, {656, 872}};
    for (const auto& p : places) {
        if (diamond(x, y, p[0], p[1])) return true;
        if (x > p[0] - 4 && x < p[0] + 34 && y > p[1] - 4 && y < p[1] + 34) return false;
    }
    return int(x / 18) % 2 == 0;
}
static bool letters(float x, float y) { return int(x / 18 + y / 40) % 2 == 0; }

// Blocks of one colour each (ASTC void-extent), white: with or without alpha, else white on black.
static std::vector<uint8_t> tiled(bool (*ink)(float, float), bool alpha, uint32_t gobs) {
    constexpr uint32_t kSide = 1024, kBlock = 6, kAcross = (kSide + kBlock - 1) / kBlock;
    const auto layout = nx::nvn::block_linear_layout(kSide, kSide, 1, 1, kBlock, kBlock, 16, gobs);
    std::vector<uint8_t> out(layout.tiled_size), low(out.size()), linear;
    std::vector<uint32_t> from(size_t(kAcross) * kAcross);
    for (int byte = 0; byte < 4; byte++) {  // each block's place, a byte of it at a time
        for (size_t k = 0; k + 16 <= low.size(); k += 16) low[k] = uint8_t(k / 16 >> (8 * byte));
        nx::nvn::deswizzle_texture(low.data(), low.size(), kSide, kSide, 1, 1, kBlock, kBlock, 16, linear, gobs);
        for (size_t k = 0; k < from.size(); k++) from[k] |= uint32_t(linear[k * 16]) << (8 * byte);
    }
    for (uint32_t y = 0; y < kAcross; y++)
        for (uint32_t x = 0; x < kAcross; x++) {
            uint8_t* to = &out[size_t(from[size_t(y) * kAcross + x]) * 16];
            const bool on = ink((float(x) + 0.5f) * kBlock, (float(y) + 0.5f) * kBlock);
            const uint8_t head[8] = {0xfc, 0xfd, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
            std::memcpy(to, head, 8);
            std::memset(to + 8, on || alpha ? 0xff : 0, 6), std::memset(to + 14, on || !alpha ? 0xff : 0, 2);
        }
    return out;
}

int main() {
    std::string why;
    for (uint32_t gobs : {0u, 8u}) {
        const LogoPicture p = menu_symbols(tiled(sheet, true, gobs), gobs, why);
        std::printf("   %s\n", why.c_str());
        check(p.width == 150 && p.height == 30 && p.ink.size() == 4500, "all five, by their alpha");
        bool right = !p.ink.empty();
        for (int k = 0; k < 5 && right; k++) right = p.ink[15 * 150 + size_t(k) * 30 + 15] == 255 && p.ink[2 * 150 + size_t(k) * 30 + 2] == 0;
        check(right, "each in its place");
    }
    check(!menu_symbols(tiled(sheet, false, 0), 0, why).ink.empty(), "without alpha, by their brightness");
    check(menu_symbols(tiled(letters, true, 0), 0, why).ink.empty(), "another texture");
    std::printf("   %s\n", why.c_str());
    check(menu_symbols(std::vector<uint8_t>(1 << 20), 0, why).ink.empty(), "an empty one");
    check(menu_symbols({1, 2, 3}, 0, why).ink.empty(), "too short");
    return g_failed != 0;
}
