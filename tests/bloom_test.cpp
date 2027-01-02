// What is left out of NieR's frame with the bloom off (nvn_bloom.h): the draws of a frame recorded on a Thor.
#include <cstdio>
#include <cstdlib>

#include "nvn/nvn_bloom.h"

using namespace nx::nvn;

static void check(bool ok, const char* what) {
    if (ok) return;
    std::printf("failed: %s\n", what);
    std::exit(1);
}

int main() {
    const char* sum = "e5d92088e52938b4";
    check(bloom_draw({}, sum, 200, 112, false, false) == BloomDraw::Other, "a game whose bloom is not known");
    check(bloom_draw({}, "", 0, 0, false, false) == BloomDraw::Other, "a draw without a fragment shader there");
    const Bloom b{sum, 200, 112};
    struct { const char* fs; uint32_t w, h; bool depth, blended; BloomDraw want; } frame[] = {
        {sum, 1920, 1080, true, true, BloomDraw::Other},                  // the light on skin
        {"c85ac5ec4b527d87", 800, 450, false, false, BloomDraw::Other},   // what is bright, and the picture for the exposure
        {"3f9d4a5900d5d566", 200, 112, false, false, BloomDraw::Other},   // made smaller
        {"7bd8ccd91fe90f22", 200, 112, false, false, BloomDraw::Other},   // blurred
        {sum, 200, 112, false, false, BloomDraw::First},
        {sum, 200, 112, false, true, BloomDraw::More},
        {sum, 200, 112, false, true, BloomDraw::More},
        {"3f9d4a5900d5d566", 100, 56, false, false, BloomDraw::Other},    // the exposure's
        {"8bdcc180babf1bba", 1920, 1080, false, false, BloomDraw::Other}, // tone mapping
    };
    for (const auto& d : frame) check(bloom_draw(b, d.fs, d.w, d.h, d.depth, d.blended) == d.want, d.fs);
    std::puts("ok");
}
