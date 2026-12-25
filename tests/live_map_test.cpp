// games/nier/live_map.cpp on a screenshot of the game with the minimap, read as raw RGBA 1920x1080 (or 1280x720):
//   g++ -std=c++20 -O2 -Igames/nier tests/live_map_test.cpp games/nier/live_map.cpp -o /tmp/live_map_test
//   ffmpeg -i shot.png -f rawvideo -pix_fmt rgba shot.rgba; /tmp/live_map_test shot.rgba 1920 1080 [inside.ppm]
// Prints whether the minimap was found, then the same for the picture with other things there instead (all "no").
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "live_map.h"

using namespace nier::live;

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    const int w = std::atoi(argv[2]), h = std::atoi(argv[3]);
    std::vector<uint32_t> all(size_t(w) * h);
    FILE* f = std::fopen(argv[1], "rb");
    if (!f || std::fread(all.data(), 4, all.size(), f) != all.size()) return 2;
    std::fclose(f);
    const int gw = kGrabWidth * w / 1920, gh = kGrabHeight * h / 1080;
    auto grab = [&](int x0, int y0) {
        std::vector<uint32_t> g;
        for (int y = 0; y < gh; y++) g.insert(g.end(), &all[(y0 + y) * w + x0], &all[(y0 + y) * w + x0] + gw);
        return g;
    };
    const auto here = grab(kGrabX * w / 1920, kGrabY * h / 1080);
    const bool found = minimap_shown(here.data(), gw, gh);
    int wrong = 0;
    for (int y = 0; y + gh < h; y += 40)
        for (int x = 0; x + gw < w - 300 * w / 1920; x += 40) wrong += minimap_shown(grab(x, y).data(), gw, gh);
    const std::vector<uint32_t> paper(here.size(), 0xffbed4d9), white(here.size(), 0xffffffff);
    wrong += minimap_shown(paper.data(), gw, gh) + minimap_shown(white.data(), gw, gh);
    std::printf("minimap: %s, wrong elsewhere: %d\n", found ? "yes" : "no", wrong);
    int side = 0;
    auto in = minimap_inside(here.data(), gw, gh, side);
    const auto t0 = std::chrono::steady_clock::now();
    in = enlarge(in, side, 4), side *= 4;
    std::printf("enlarged to %d in %.1f ms\n", side, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    if (argc > 4) {
        FILE* o = std::fopen(argv[4], "wb");
        std::fprintf(o, "P6\n%d %d\n255\n", side, side);
        for (uint32_t t : in) std::fputc(t >> 16 & 255, o), std::fputc(t >> 8 & 255, o), std::fputc(t & 255, o);
        std::fclose(o);
    }
    return found && !wrong ? 0 : 1;
}
