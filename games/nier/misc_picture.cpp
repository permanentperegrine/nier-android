#include "misc_picture.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "import/nier_shaders.h"
#include "logo_file.h"

namespace nier::live {

namespace {

constexpr uint32_t kInfoSize = 0x100, kSpriteSize = 0x60;

uint32_t word(const std::vector<uint8_t>& d, uint64_t at) {
    uint32_t v = 0;
    if (at + 4 <= d.size()) std::memcpy(&v, d.data() + at, 4);
    return v;
}
float number(const std::vector<uint8_t>& d, uint64_t at) {
    const uint32_t v = word(d, at);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

struct Part {
    uint32_t left = 0, top = 0, width = 0, height = 0;
};

// The first picture of the .uvd; the whole texture when it has none that fits.
Part part_of(const std::vector<uint8_t>& uvd, uint32_t w, uint32_t h) {
    const Part whole{0, 0, w, h};
    const uint64_t at = word(uvd, 8);
    if (!word(uvd, 4) || !at || at + kSpriteSize > uvd.size()) return whole;
    const float across = number(uvd, at + 0x58) * float(w), down = number(uvd, at + 0x5c) * float(h);
    const float v[4] = {number(uvd, at + 0x48) * across, number(uvd, at + 0x4c) * down, number(uvd, at + 0x50) * across, number(uvd, at + 0x54) * down};
    for (float x : v)
        if (!(x >= 0 && x <= 4096)) return whole;
    const Part p{uint32_t(std::lround(v[0])), uint32_t(std::lround(v[1])), uint32_t(std::lround(v[2])), uint32_t(std::lround(v[3]))};
    if (p.width < 8 || p.height < 8 || p.left + p.width > w || p.top + p.height > h) return whole;
    return p;
}

}  // namespace

MiscPicture misc_picture(const std::vector<uint8_t>& wta, const std::vector<uint8_t>& wtp, const std::vector<uint8_t>& uvd, std::string& why) {
    if (wta.size() < 32 || std::memcmp(wta.data(), "WTB\0", 4) != 0 || !word(wta, 8)) return why = "not a list of textures", MiscPicture{};
    const uint64_t info = word(wta, 28), at = word(wta, word(wta, 12));
    if (!info || info + kInfoSize > wta.size() || at >= wtp.size()) return why = "the list does not fit its texture", MiscPicture{};
    const uint32_t format = word(wta, info + 4), w = word(wta, info + 12), h = word(wta, info + 16);
    char s[96];
    std::snprintf(s, sizeof s, "%ux%u of format %x, %zu bytes", w, h, format, wtp.size() - size_t(at));
    why = s;
    if (!w || !h || w > 4096 || h > 4096) return {};
    const std::vector<uint32_t> texels = texture_texels(wtp.data() + at, wtp.size() - at, format, w, h);
    if (texels.empty()) return {};
    const Part p = part_of(uvd, w, h);
    MiscPicture out{int(p.width), int(p.height), std::vector<uint32_t>(size_t(p.width) * p.height)};
    for (uint32_t y = 0; y < p.height; y++)
        for (uint32_t x = 0; x < p.width; x++) {
            const uint32_t v = texels[size_t(p.top + y) * w + p.left + x];  // ABGR
            out.argb[size_t(y) * p.width + x] = (v & 0xff00ff00u) | (v & 0xff) << 16 | (v >> 16 & 0xff);
        }
    return out;
}

#if defined(__ANDROID__)  // where the build has read_cpk
std::map<int, MiscPicture> trophy_pictures(const std::string& romfs, std::string& why) {
    static const std::string kName = "misctex/misctex_trophy_";
    const auto wanted = [](const std::string& low) { return low.compare(0, kName.size(), kName) == 0; };
    std::map<int, MiscPicture> out;
    why = "in none of the game's files";
    for (int k = -1; k < 40 && out.empty(); k++) {
        if (k == 9) continue;
        char name[16];
        std::snprintf(name, sizeof name, "/data%03d.cpk", k < 0 ? 9 : k);  // where they are in update 1.0.3 first
        std::string error;
        std::map<int, std::vector<uint8_t>> parts[3];  // .wta, .wtp, .uvd
        for (const auto& [path, data] : read_cpk_files(romfs + name, wanted, error)) {
            const int n = std::atoi(path.c_str() + kName.size());
            for (auto& [file, content] : read_dat(data)) {
                const std::string end = file.size() > 4 ? file.substr(file.size() - 4) : "";
                for (int j = 0; j < 3; j++)
                    if (end == (const char*[]){".wta", ".wtp", ".uvd"}[j]) parts[j][n] = std::move(content);
            }
        }
        if (k < 0 && !error.empty()) why = error;
        for (const auto& [n, list] : parts[0]) {
            std::string what;
            MiscPicture p = misc_picture(list, parts[1][n], parts[2][n], what);
            if (out.empty()) why = std::string(name + 1) + ": " + what;
            if (!p.argb.empty()) out.emplace(n, std::move(p));
        }
    }
    return out;
}
#endif

}  // namespace nier::live
