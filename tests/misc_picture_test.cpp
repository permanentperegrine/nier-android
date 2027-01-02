// games/nier/misc_picture.cpp on a made-up list, texture and place (none of the game's art is here).
#include <cstdio>
#include <cstring>

#include "misc_picture.h"
#include "nvn/nvn_tiling.h"

static int g_failed = 0;
#define CHECK(ok) ((ok) ? void() : (std::printf("FAILED, line %d: %s\n", __LINE__, #ok), void(++g_failed)))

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

// One texture, as the game lists it.
static std::vector<uint8_t> list(uint32_t format, uint32_t w, uint32_t h, uint32_t bytes) {
    std::vector<uint8_t> d(0x180);
    const uint32_t head[8] = {0x425457, 3, 1, 0x20, 0x40, 0x60, 0x70, 0x80};
    for (int k = 0; k < 8; k++) put(d, size_t(k) * 4, head[k]);
    put(d, 0x40, bytes);
    const uint32_t info[7] = {0, format, 1, w, h, 1, 1};
    for (int k = 0; k < 7; k++) put(d, 0x80 + size_t(k) * 4, info[k]);
    return d;
}

static void put(std::vector<uint8_t>& d, size_t at, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    put(d, at, v);
}

int main() {
    using nier::live::misc_picture;
    std::string why;
    const auto half = [](float x, float y) { return x < 64 && y > 128; };
    for (const uint32_t format : {0x79u + 4, 0x25u}) {  // ASTC 6x6 and RGBA8
        const bool plain = format == 0x25;
        const std::vector<uint8_t> texture = tiled(256, 256, plain ? 1 : 6, plain ? 4 : 16, half), wta = list(format, 256, 256, uint32_t(texture.size()));
        const auto whole = misc_picture(wta, texture, {}, why);
        CHECK(whole.width == 256 && whole.height == 256 && whole.argb.size() == 65536);
        if (whole.argb.size() != 65536) continue;
        CHECK(whole.argb[200 * 256 + 20] >> 24 == 0xff && whole.argb[200 * 256 + 100] >> 24 == 0 && whole.argb[20 * 256 + 20] >> 24 == 0);

        std::vector<uint8_t> uvd(0x10 + 0x60);
        put(uvd, 4, 1u), put(uvd, 8, 0x10u);
        const float place[6] = {32, 100, 80, 120, 1 / 256.f, 1 / 256.f};
        for (int k = 0; k < 6; k++) put(uvd, 0x58 + size_t(k) * 4, place[k]);
        const auto part = misc_picture(wta, texture, uvd, why);
        CHECK(part.width == 80 && part.height == 120);
        if (part.width != 80) continue;
        CHECK(part.argb[80 * 80 + 4] >> 24 == 0xff && part.argb[80 * 80 + 60] >> 24 == 0 && part.argb[4 * 80 + 4] >> 24 == 0);
        put(uvd, 0x58, 250.f);  // reaches over the edge
        CHECK(misc_picture(wta, texture, uvd, why).width == 256);
        put(uvd, 0x58, 0x7fc00000u);
        CHECK(misc_picture(wta, texture, uvd, why).width == 256);

        const std::vector<uint8_t> some(texture.begin(), texture.begin() + 1000);
        CHECK(misc_picture(wta, some, {}, why).argb.empty());
    }
    CHECK(misc_picture(list(0x4d, 256, 256, 65536), std::vector<uint8_t>(65536), {}, why).argb.empty() && why.find("format 4d") != std::string::npos);
    CHECK(misc_picture({}, {}, {}, why).argb.empty() && misc_picture(list(0x25, 1u << 30, 4, 64), std::vector<uint8_t>(64), {}, why).argb.empty());
    std::printf(g_failed ? "%d failed\n" : "ok\n", g_failed);
    return g_failed != 0;
}
