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

    // Fades: the map goes (all at once, or from the left), then its frame; the scene is the picture at the left.
    const auto scene = grab(300 * w / 1920, 400 * h / 1080), wall = std::vector<uint32_t>(here.size(), 0xff505a60);
    int bad = 0;
    for (int kind = 0; kind < 6; kind++) {
        const std::vector<uint32_t>& behind = kind < 4 ? scene : wall;
        const bool unknown = kind == 2 || kind == 3;  // a map in colours never seen before
        auto map = here;
        if (unknown)
            for (int y = gh / 10; y < gh * 9 / 10; y++)
                for (int x = gw / 10; x < gw * 9 / 10; x++) map[y * gw + x] ^= 0x00102030;
        MapKeeper keeper;
        uint64_t now = 0;
        for (int k = 0; k < 40; k++) keeper.take(map.data(), gw, gh, now += 33'000'000);
        const auto whole = keeper.picture();
        int s = 0;
        const bool right = whole == minimap_inside(map.data(), gw, gh, s);
        for (int step = 0; step < 60; step++) {
            auto t = map;
            const double a = std::max(0.0, 1 - step / 14.0);
            for (int y = gh / 20; y < gh * 19 / 20; y++)
                for (int x = gw / 20; x < gw * 19 / 20; x++) {
                    uint32_t& p = t[y * gw + x];
                    const uint32_t b = behind[y * gw + x];
                    if (kind % 2) {
                        if (x < gw * (1 - a)) p = b;
                    } else {
                        uint32_t mixed = 0xff000000u;
                        for (int c = 0; c < 24; c += 8) mixed |= uint32_t((p >> c & 255) * a + (b >> c & 255) * (1 - a)) << c;
                        p = mixed;
                    }
                }
            if (step > 25) t = behind;
            keeper.take(t.data(), gw, gh, now += 33'000'000);
        }
        const bool kept = keeper.picture() == whole;
        std::printf("fade %d: map taken %s, kept %s\n", kind, right ? "yes" : "no", kept ? "yes" : "no");
        bad += !right || !kept;
    }
    return found && !wrong && !bad ? 0 : 1;
}
