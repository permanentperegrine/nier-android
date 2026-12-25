// games/nier/logo_file.cpp on a made-up list and texture, tiled as the console has them (none of the game's art is here):
//   g++ -std=c++20 -O2 -Igames/nier -Iruntime/src tests/logo_file_test.cpp games/nier/logo.cpp games/nier/logo_file.cpp
//       games/nier/import/nier_shaders.cpp runtime/src/nvn/nvn_astc.cpp runtime/src/nvn/nvn_tiling.cpp -o /tmp/logo_file_test && /tmp/logo_file_test
#include <cmath>
#include <cstdio>
#include <cstring>

#include "logo_file.h"
#include "nvn/nvn_tiling.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

// The stand-in of logo_test.cpp, in the screen's units.
static bool emblem(float x, float y) { return std::fabs(x - 513) / 101 + std::fabs(y - 438) / 116 < 1; }
static bool letters(float x, float y) {
    for (int k = 0; k < 5; k++)
        if (x > 616 + float(k) * 107 && x < 704 + float(k) * 111.5f && y > 371 && y < 488) return std::fabs(y - 430) > 20 || int(x) % 3 == 0;
    return x > 625 && x < 1148 && y > 507 && y < 542 && int(x / 12) % 2 == 0;
}

// 1024 wide: the lettering, the emblem below it, and other things around them.
static bool sheet(float x, float y) {
    if (y < 30) return int(x / 20) % 2 == 0;
    if (x > 900 && y > 60) return int(y / 40) % 2 == 0;
    if (y < 385) return letters(600 + x / 1.4f, 320 + (y - 60) / 1.4f);
    return x < 340 ? emblem(400 + x / 1.4f, 310 + (y - 390) / 1.4f) : y > 430 && int(x + y) % 90 < 50;
}

static void put(std::vector<uint8_t>& d, size_t at, uint32_t v) {
    if (d.size() < at + 4) d.resize(at + 4);
    std::memcpy(&d[at], &v, 4);
}

// Blocks of one colour each (ASTC void-extent) or RGBA8 texels, tiled: from where untiling takes each block.
static std::vector<uint8_t> tiled(uint32_t w, uint32_t h, uint32_t block, uint32_t bytes, bool (*ink)(float, float)) {
    const auto layout = nx::nvn::block_linear_layout(w, h, 1, 1, block, block, bytes);
    const uint32_t bw = (w + block - 1) / block, bh = (h + block - 1) / block;
    std::vector<uint8_t> out(layout.tiled_size), low(out.size()), linear;
    std::vector<uint32_t> from(size_t(bw) * bh);
    for (int byte = 0; byte < 4; byte++) {  // each block's place, a byte of it at a time
        for (size_t k = 0; k + bytes <= low.size(); k += bytes) low[k] = uint8_t(k / bytes >> (8 * byte));
        nx::nvn::deswizzle_texture(low.data(), low.size(), w, h, 1, 1, block, block, bytes, linear);
        for (size_t k = 0; k < from.size(); k++) from[k] |= uint32_t(linear[k * bytes]) << (8 * byte);
    }
    for (uint32_t y = 0; y < bh; y++)
        for (uint32_t x = 0; x < bw; x++) {
            uint8_t* to = &out[size_t(from[size_t(y) * bw + x]) * bytes];
            const bool on = ink((float(x) + 0.5f) * float(block), (float(y) + 0.5f) * float(block));
            if (block == 1) {
                const uint32_t t = on ? 0xffffffffu : 0x00ffffffu;
                std::memcpy(to, &t, 4);
                continue;
            }
            const uint8_t head[8] = {0xfc, 0xfd, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
            std::memcpy(to, head, 8), std::memset(to + 8, 0xff, 6), std::memset(to + 14, on ? 0xff : 0, 2);
        }
    return out;
}

static std::vector<uint8_t> list(const std::vector<std::pair<uint32_t, uint32_t>>& textures, uint32_t w, uint32_t h) {
    std::vector<uint8_t> d;
    const uint32_t n = uint32_t(textures.size());
    const uint32_t head[8] = {0x425457, 1, n, 32, 32 + 4 * n, 32 + 8 * n, 32 + 12 * n, 32 + 16 * n};
    for (int k = 0; k < 8; k++) put(d, size_t(k) * 4, head[k]);
    for (uint32_t k = 0; k < n; k++) put(d, 32 + 4 * k, textures[k].first), put(d, 32 + 4 * n + 4 * k, textures[k].second);
    for (uint32_t k = 0; k < n; k++) put(d, 32 + 16 * n + 12 * k, 7), put(d, 36 + 16 * n + 12 * k, w), put(d, 40 + 16 * n + 12 * k, h);
    return d;
}

int main() {
    const Say say = [](const std::string& s) { std::printf("    %s\n", s.c_str()); };
    const auto stripes = [](float x, float) { return int(x / 50) % 2 == 0; };
    const std::vector<uint8_t> a = tiled(512, 512, 6, 16, stripes), b = tiled(1024, 1024, 6, 16, sheet), c = tiled(1024, 1024, 1, 4, sheet);
    std::vector<uint8_t> both = a;
    both.resize((a.size() + 4095) & ~size_t(4095));
    const uint32_t second = uint32_t(both.size());
    both.insert(both.end(), b.begin(), b.end());
    const std::vector<std::pair<uint32_t, uint32_t>> places = {{0, uint32_t(a.size())}, {second, uint32_t(b.size())}};
    const LogoPicture named = logo_in_textures(list(places, 1024, 1024), both, say);
    check(named.width > 1440 && named.width < 1520 && named.height > 440 && named.height < 500, "in the second of two textures");
    check(!logo_in_textures(list(places, 0, 0), both, say).ink.empty(), "without its size in the list");
    check(!logo_in_textures(list({{0, uint32_t(c.size())}}, 1024, 1024), c, say).ink.empty(), "uncompressed");
    check(logo_in_textures(list({{0, uint32_t(a.size())}}, 512, 512), a, say).ink.empty(), "a texture without it");
    check(logo_in_textures({1, 2, 3}, a, say).ink.empty() && logo_in_textures(list({{1u << 30, 1u << 30}}, 1, 1), a, say).ink.empty(), "broken lists");
    return g_failed != 0;
}
