#include "logo_file.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "import/nier_shaders.h"
#include "nvn/nvn_astc.h"
#include "nvn/nvn_tiling.h"
#if defined(__ANDROID__)
#include "nvn/nvn_vk.h"
#endif

namespace nier::live {

namespace {

enum Kind { kAstc, kBc1, kBc3, kBc4, kRgba };
struct Format {
    const char* name;
    Kind kind;
    uint32_t block_w, block_h, bytes;
};
// Most of the game's 2D pictures are the first; BC7 is not among them.
constexpr Format kFormats[] = {
    {"ASTC 6x6", kAstc, 6, 6, 16}, {"ASTC 4x4", kAstc, 4, 4, 16}, {"ASTC 5x5", kAstc, 5, 5, 16}, {"ASTC 8x8", kAstc, 8, 8, 16},
    {"BC3", kBc3, 4, 4, 16},       {"BC1", kBc1, 4, 4, 8},        {"BC4", kBc4, 4, 4, 8},        {"RGBA8", kRgba, 1, 1, 4},
};

uint32_t word(const std::vector<uint8_t>& d, uint64_t at) {
    uint32_t v = 0;
    if (at + 4 <= d.size()) std::memcpy(&v, d.data() + at, 4);
    return v;
}

std::string hex(const std::vector<uint8_t>& d, uint64_t at, int words) {
    std::string s;
    for (int k = 0; k < words && at + 4 * uint64_t(k) + 4 <= d.size(); k++) {
        char b[12];
        std::snprintf(b, sizeof b, " %x", word(d, at + 4 * uint64_t(k)));
        s += b;
    }
    return s;
}

uint32_t pack(int r, int g, int b, int a) { return uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16 | uint32_t(a) << 24; }

void bc_colours(const uint8_t* s, bool punch, uint32_t out[16]) {
    const int c0 = s[0] | s[1] << 8, c1 = s[2] | s[3] << 8;
    int c[4][4] = {};
    const auto wide = [](int v, int* to) { to[0] = (v >> 11) * 255 / 31, to[1] = (v >> 5 & 63) * 255 / 63, to[2] = (v & 31) * 255 / 31, to[3] = 255; };
    wide(c0, c[0]), wide(c1, c[1]);
    for (int k = 0; k < 4; k++) {
        if (c0 > c1 || !punch) c[2][k] = (2 * c[0][k] + c[1][k]) / 3, c[3][k] = (c[0][k] + 2 * c[1][k]) / 3;
        else c[2][k] = (c[0][k] + c[1][k]) / 2, c[3][k] = 0;
    }
    for (int k = 0; k < 16; k++) {
        const int* p = c[s[4 + k / 4] >> (k % 4 * 2) & 3];
        out[k] = pack(p[0], p[1], p[2], p[3]);
    }
}

void bc_ramp(const uint8_t* s, uint8_t out[16]) {
    int v[8] = {s[0], s[1]};
    for (int k = 1; k < 7; k++) v[k + 1] = s[0] > s[1] ? ((7 - k) * s[0] + k * s[1]) / 7 : k < 5 ? ((5 - k) * s[0] + k * s[1]) / 5 : k == 5 ? 0 : 255;
    uint64_t bits = 0;
    for (int k = 0; k < 6; k++) bits |= uint64_t(s[2 + k]) << (8 * k);
    for (int k = 0; k < 16; k++) out[k] = uint8_t(v[bits >> (3 * k) & 7]);
}

// 0xAABBGGRR texels of the first level; empty when the bytes are not of this format.
std::vector<uint32_t> decode(const uint8_t* data, uint64_t size, const Format& f, uint32_t w, uint32_t h, uint32_t gobs) {
    std::vector<uint8_t> linear;
    if (nx::nvn::deswizzle_texture(data, size, w, h, 1, 1, f.block_w, f.block_h, f.bytes, linear, gobs).empty()) return {};
    std::vector<uint32_t> out(size_t(w) * h);
    const uint32_t bw = (w + f.block_w - 1) / f.block_w, bh = (h + f.block_h - 1) / f.block_h;
    if (f.kind == kAstc) {
        const uint64_t bad = nx::nvn::astc_decode_image(linear.data(), w, h, 1, f.block_w, f.block_h, false, reinterpret_cast<uint8_t*>(out.data()));
        if (bad * 50 > uint64_t(bw) * bh) return {};
    } else if (f.kind == kRgba) {
        std::memcpy(out.data(), linear.data(), out.size() * 4);
    } else {
        for (uint32_t y = 0; y < bh; y++)
            for (uint32_t x = 0; x < bw; x++) {
                const uint8_t* s = linear.data() + (uint64_t(y) * bw + x) * f.bytes;
                uint32_t texels[16];
                uint8_t ramp[16];
                if (f.kind != kBc4) bc_colours(f.kind == kBc3 ? s + 8 : s, f.kind == kBc1, texels);
                if (f.kind != kBc1) bc_ramp(s, ramp);
                for (uint32_t k = 0; k < 16; k++) {
                    const uint32_t tx = x * 4 + k % 4, ty = y * 4 + k / 4;
                    if (tx >= w || ty >= h) continue;
                    out[size_t(ty) * w + tx] = f.kind == kBc1 ? texels[k] : f.kind == kBc3 ? (texels[k] & 0xffffff) | uint32_t(ramp[k]) << 24
                                                                                          : pack(ramp[k], ramp[k], ramp[k], 255);
                }
            }
    }
    return out;
}

struct Way {
    const Format* format;
    uint32_t width, height, gobs;
    bool named;      // the sizes are in the list
    uint64_t spare;  // bytes that this way leaves over
};

// The ways to read `size` bytes as one picture, the likeliest first.
std::vector<Way> ways(uint64_t size, const std::vector<uint32_t>& numbers) {
    std::vector<Way> out;
    std::vector<uint32_t> sides;
    for (uint32_t s = 64; s <= 4096; s *= 2) sides.push_back(s);
    for (uint32_t n : numbers)
        if (n >= 64 && n <= 4096 && std::find(sides.begin(), sides.end(), n) == sides.end()) sides.push_back(n);
    const auto named = [&](uint32_t w, uint32_t h) {
        for (size_t k = 0; k + 1 < numbers.size(); k++)
            if (numbers[k] == w && numbers[k + 1] == h) return true;
        return false;
    };
    for (const Format& f : kFormats)
        for (uint32_t w : sides)
            for (uint32_t h : sides) {
                if (w < 200 || uint64_t(w) * h > (2048ull * 2048)) continue;
                uint64_t last = 0;
                for (uint32_t gobs : {0u, 16u, 8u, 4u, 2u, 1u}) {
                    const uint64_t need = nx::nvn::block_linear_layout(w, h, 1, 1, f.block_w, f.block_h, f.bytes, gobs).tiled_size;
                    // A chain of smaller levels adds a third at most.
                    if (!need || need > size || need == last || need * 3 < size * 2) continue;
                    if (!gobs) last = need;
                    out.push_back({&f, w, h, gobs, named(w, h), size - need});
                }
            }
    std::stable_sort(out.begin(), out.end(), [](const Way& a, const Way& b) {
        return a.named != b.named ? a.named : a.spare < b.spare;
    });
    if (out.size() > 60) out.resize(60);
    return out;
}

}  // namespace

std::vector<uint32_t> texture_texels(const uint8_t* data, uint64_t size, uint32_t nvn_format, uint32_t width, uint32_t height) {
    constexpr uint8_t kSides[14][2] = {{4, 4}, {5, 4}, {5, 5}, {6, 5}, {6, 6}, {8, 5}, {8, 6}, {8, 8}, {10, 5}, {10, 6}, {10, 8}, {10, 10}, {12, 10}, {12, 12}};
    Format f{};
    if (nvn_format >= 0x79 && nvn_format <= 0x94) {
        const uint8_t* s = kSides[(nvn_format - 0x79) % 14];
        f = {"ASTC", kAstc, s[0], s[1], 16};
    } else {
        switch (nvn_format) {
            case 0x41: case 0x42: case 0x45: case 0x46: f = {"BC1", kBc1, 4, 4, 8}; break;
            case 0x44: case 0x48: f = {"BC3", kBc3, 4, 4, 16}; break;
            case 0x49: f = {"BC4", kBc4, 4, 4, 8}; break;
            case 0x25: case 0x37: case 0x38: f = {"RGBA8", kRgba, 1, 1, 4}; break;
#if defined(__ANDROID__)  // with the runtime's own, which the tests here are built without
            case 0x4d: case 0x4e: {
                std::vector<uint8_t> linear;
                if (nx::nvn::deswizzle_texture(data, size, width, height, 1, 1, 4, 4, 16, linear).empty()) return {};
                std::vector<uint32_t> out(size_t(width) * height);
                nx::nvn::bc_decode(nvn_format, linear.data(), width, height, 1, reinterpret_cast<uint8_t*>(out.data()));
                return out;
            }
#endif
            default: return {};
        }
    }
    return decode(data, size, f, width, height, 0);
}

LogoPicture logo_in_textures(const std::vector<uint8_t>& wta, const std::vector<uint8_t>& wtp, const Say& say) {
    say("list of " + std::to_string(wta.size()) + " bytes, textures of " + std::to_string(wtp.size()) + ":" + hex(wta, 0, 16));
    const uint32_t count = word(wta, 8), offsets = word(wta, 12), sizes = word(wta, 16), info = word(wta, 28);
    if (wta.size() < 32 || std::memcmp(wta.data(), "WTB", 3) != 0 || !count || count > 256 || uint64_t(offsets) + 4 * count > wta.size() ||
        uint64_t(sizes) + 4 * count > wta.size()) {
        say("not the list that was expected");
        return {};
    }
    const uint32_t each = info && info < wta.size() ? uint32_t((wta.size() - info) / count) : 0;
    for (uint32_t k = 0; k < count; k++) {
        const uint64_t at = word(wta, offsets + 4 * k), size = word(wta, sizes + 4 * k);
        // What the list says of it, as 32 and as 16 bits: its width and height should be among them.
        std::vector<uint32_t> numbers, halves;
        for (uint32_t j = 0; j + 4 <= std::min(each, 256u); j += 4) {
            const uint32_t v = word(wta, info + uint64_t(k) * each + j);
            numbers.push_back(v), halves.push_back(v & 0xffff), halves.push_back(v >> 16);
        }
        numbers.push_back(0), numbers.insert(numbers.end(), halves.begin(), halves.end());
        say("texture " + std::to_string(k) + ": " + std::to_string(size) + " bytes at " + std::to_string(at) + ", listed as" +
            hex(wta, info + uint64_t(k) * each, int(std::min(each, 96u) / 4)) + ", begins" + hex(wtp, at, 4));
        if (at >= wtp.size() || size < 8192) continue;
        int read = 0;
        for (const Way& w : ways(std::min<uint64_t>(size, wtp.size() - at), numbers)) {
            const std::vector<uint32_t> texels = decode(wtp.data() + at, std::min<uint64_t>(size, wtp.size() - at), *w.format, w.width, w.height, w.gobs);
            if (texels.empty()) continue;
            read++;
            LogoPicture logo = logo_in_texture(logo_picture(texels.data(), int(w.width), int(w.height)));
            if (logo.ink.empty()) continue;
            say("the logo is in texture " + std::to_string(k) + ", read as " + std::to_string(w.width) + "x" + std::to_string(w.height) +
                " " + w.format->name + ", blocks of " + std::to_string(w.gobs));
            return logo;
        }
        say("  read in " + std::to_string(read) + " ways, no logo");
    }
    return {};
}

#if defined(__ANDROID__)  // where the build has read_cpk
LogoPicture logo_from_files(const std::string& romfs, const Say& say) {
    // Where it is in update 1.0.3 first.
    std::vector<int> order = {9};
    for (int k = 0; k < 40; k++)
        if (k != 9) order.push_back(k);
    for (int n : order) {
        char name[16];
        std::snprintf(name, sizeof name, "/data%03d.cpk", n);
        std::string error;
        const std::vector<uint8_t> dat = read_cpk(romfs + name, "ui/ui_loading.dat", error), dtt = read_cpk(romfs + name, "ui/ui_loading.dtt", error);
        if (n == 9 && !error.empty()) say(error);
        if (dat.empty() || dtt.empty()) continue;
        std::vector<uint8_t> list, textures;
        for (const auto* archive : {&dat, &dtt})
            for (auto& [file, data] : read_dat(*archive)) {
                say(std::string(name + 1) + ": " + file + ", " + std::to_string(data.size()) + " bytes:" + hex(data, 0, 4));
                const std::string end = file.size() > 4 ? file.substr(file.size() - 4) : "";
                if (end == ".wta") list = std::move(data);
                else if (end == ".wtp") textures = std::move(data);
            }
        if (!list.empty() && !textures.empty()) return logo_in_textures(list, textures, say);
        say("no textures in it");
        return {};
    }
    say("ui_loading is in none of the game's files");
    return {};
}
#endif

}  // namespace nier::live
