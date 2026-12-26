// games/nier/map_pieces.cpp:
//   g++ -std=c++20 -O2 -Igames/nier tests/map_pieces_test.cpp games/nier/map_pieces.cpp games/nier/map_icons.cpp -o /tmp/map_pieces_test && /tmp/map_pieces_test
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "map_pieces.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

static MapPiece piece(uint64_t part, double x, double y, bool plain = false) {
    MapPiece p;
    p.part = part, p.x = x, p.y = y, p.plain = plain;
    p.look.picture = part + 1000, p.look.part = part, p.look.left = p.look.top = -512, p.look.right = p.look.bottom = 512;
    p.look.texture_width = p.look.texture_height = 1024;
    return p;
}

int main() {
    const std::string folder = "/tmp/map_pieces_test";
    if (std::system(("rm -rf " + folder).c_str())) return 1;
    MapPieces store(folder);
    check(!store.load() && store.maps().empty(), "nothing at first");

    std::vector<uint32_t> texels(1024 * 1024, 0xff524968);
    check(is_plain(half_picture(texels.data(), 1024, 1024)), "a plain one");
    for (int y = 100; y < 300; y++)
        for (int x = 100; x < 300; x++) texels[size_t(y * 1024 + x)] = 0xff88a0a8;
    const PiecePicture half = half_picture(texels.data(), 1024, 1024);
    check(half.width == 512 && half.height == 512 && half.texels[100 * 512 + 100] == 0xff88a0a8 && half.texels[20 * 512 + 100] == 0xff524968 && !is_plain(half),
          "half as large, with its colours");
    const uint64_t name = store.add(half);
    PiecePicture back;
    check(name && store.read(name, back) && back.width == 512 && back.texels == half.texels, "a picture written and read");
    check(!store.read(name + 2, back), "not one that is not there");

    check(store.take({piece(1, 0, 0), piece(2, 1024, 0)}) && store.count() == 2, "a map");
    check(!store.take({piece(1, 0, 0), piece(2, 1024, 0)}), "nothing new");
    check(store.take({piece(7, 0, 0), piece(8, 0, 1024), piece(50, 1024, 1024, true)}) && store.maps().size() == 2, "another one");
    check(store.take({piece(50, 0, 0, true), piece(9, 5, 5)}) && store.maps().size() == 3, "a plain piece connects none");
    check(store.take({piece(2, 100, 100), piece(3, 100, 1124)}) && store.maps().size() == 3 && store.count() == 8, "more of the first");
    check(std::fabs(store.find(3)->x - 1024) < 0.01 && std::fabs(store.find(3)->y - 1024) < 0.01, "in its place there");
    check(store.take({piece(3, 0, 0), piece(8, 1024, 0)}) && store.maps().size() == 2, "a way between the two: one map");
    check(std::fabs(store.find(7)->x - store.find(1)->x - 2048) < 0.01 && std::fabs(store.find(7)->y - store.find(1)->y) < 0.01, "and their places fit");
    check(!store.take({piece(1, 0, 0), piece(7, 0, 0)}) && store.maps().size() == 2, "places that do not fit change nothing of it");
    check(store.take({piece(1, 0, 0), piece(4, 1024, 0)}) && !store.find(2) && store.find(4), "another picture of the same ground");

    check(store.save(), "written");
    MapPieces next(folder);
    check(next.load() && next.count() == store.count() && next.maps().size() == store.maps().size() && next.find(4)->look.right == 512 &&
              next.find(50)->plain && next.find(4)->look.picture == 1004, "and read");
    FILE* f = std::fopen((folder + "/index").c_str(), "r+b");
    std::fseek(f, -20, SEEK_END), std::fputc('7', f), std::fclose(f);
    check(!next.load() && next.maps().empty(), "one that was changed is not taken");
    std::printf("%s\n", g_failed ? "FAILED" : "all ok");
    return g_failed != 0;
}
