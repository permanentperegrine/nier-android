// games/nier/map_looks.cpp:
//   g++ -std=c++20 -O2 -Igames/nier tests/map_looks_test.cpp games/nier/map_looks.cpp -o /tmp/map_looks_test && /tmp/map_looks_test
#include <cstdio>
#include <string>

#include "map_looks.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

int main() {
    const std::string path = "/tmp/map_looks_test.bin";
    std::remove(path.c_str());
    MapLooks looks, back;
    for (uint32_t k = 0; k < 3; k++)
        for (uint64_t n = 0; n <= k; n++) {
            MapQuad q;
            q.picture = 100 + n, q.part = 7 * n, q.m[0] = q.m[4] = 1.5f, q.m[2] = float(k), q.left = q.top = -8, q.right = q.bottom = 8;
            q.icon = true, q.alpha = 0.5f, q.texture_width = 1024;
            looks.kinds[k * 1000].push_back(q);
            looks.pictures[100 + n] = {4, 2, std::vector<uint32_t>(8, uint32_t(n))};
        }
    check(!load_looks(path, back), "no file");
    check(save_looks(path, looks) && load_looks(path, back) && back.kinds.size() == 3 && back.pictures.size() == 3, "written and read");
    const MapQuad& q = back.kinds[2000][2];
    check(q.icon && q.m[2] == 2 && q.m[4] == 1.5f && q.alpha == 0.5f && q.part == 14 && q.texture_width == 1024 && q.picture != 102 &&
              back.pictures[q.picture].texels == std::vector<uint32_t>(8, 2), "as it was, under another name");
    MapLooks again;
    check(save_looks(path, back) && load_looks(path, again) && again.kinds[2000][2].picture == q.picture, "which it keeps");

    std::vector<uint8_t> data;
    FILE* f = std::fopen(path.c_str(), "rb");
    for (int c; (c = std::fgetc(f)) != EOF;) data.push_back(uint8_t(c));
    std::fclose(f);
    int taken = 0;
    const auto attempt = [&](const std::vector<uint8_t>& d) {
        f = std::fopen(path.c_str(), "wb");
        if (!d.empty()) std::fwrite(d.data(), 1, d.size(), f);
        std::fclose(f);
        taken += load_looks(path, back) || !back.kinds.empty();
    };
    for (size_t n = 0; n < data.size(); n++) attempt({data.begin(), data.begin() + long(n)});
    for (size_t n = 0; n < data.size(); n++) {
        auto d = data;
        d[n] ^= 0x41;
        attempt(d);
    }
    check(taken == 0, "a file that is cut short or changed is not taken");
    looks.pictures.erase(101);
    check(!save_looks(path, looks), "a look without its picture is not written");
    std::remove(path.c_str());
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed != 0;
}
