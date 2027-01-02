#pragma once
// NX_DISABLE_BLOOM where a game's bloom is known (set_bloom). The last step of a bloom adds its blurred pictures up in a small
// target, which the tone mapping then adds to the scene. Off: that target is cleared to black instead, as it is where nothing is
// bright, so that no older bloom stays in it. All before that goes on: the exposure is measured from the same pictures.
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace nx::nvn {

struct Bloom {
    std::string sum_fs;               // the fragment shader that adds up; it may have other uses at other sizes
    uint32_t width = 0, height = 0;   // of the target
};
inline Bloom& bloom() {
    static Bloom& b = *new Bloom;
    return b;
}
inline void set_bloom(Bloom b) { bloom() = std::move(b); }  // once, before the first draw

enum class BloomDraw {
    Other,
    First,  // takes the target's place: black instead
    More,   // added to it: left out
};
inline BloomDraw bloom_draw(const Bloom& b, std::string_view fs, uint32_t width, uint32_t height, bool depth, bool blended) {
    if (b.sum_fs.empty() || fs != b.sum_fs || width != b.width || height != b.height || depth) return BloomDraw::Other;
    return blended ? BloomDraw::More : BloomDraw::First;
}

}  // namespace nx::nvn
