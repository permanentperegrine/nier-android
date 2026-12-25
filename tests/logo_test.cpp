// games/nier/logo.cpp on a made-up emblem and lettering of the logo's proportions (none of the game's art is here):
//   g++ -std=c++20 -O2 -Igames/nier tests/logo_test.cpp games/nier/logo.cpp -o /tmp/logo_test && /tmp/logo_test
#include <cmath>
#include <cstdio>
#include <functional>

#include "logo.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

// Ink of the stand-in at a place on the screen: a diamond, and bars for the five letters and the line below them.
static bool ink(float x, float y) {
    if (std::fabs(x - 513) / 101 + std::fabs(y - 438) / 116 < 1) return true;
    for (int k = 0; k < 5; k++)
        if (x > 616 + float(k) * 110 && x < 710 + float(k) * 109 && y > 372 && y < 488 && std::fabs(y - 430) > 20) return true;
    return x > 625 && x < 1148 && y > 507 && y < 540 && int(x / 12) % 2 == 0;
}

// A piece of the screen from its box, its texels as 0xAABBGGRR.
static LogoPiece piece(float l, float t, float r, float b, const std::function<uint32_t(float, float)>& texel) {
    const int w = int(r - l), h = int(b - t);
    std::vector<uint32_t> texels;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) texels.push_back(texel(l + float(x) + 0.5f, t + float(y) + 0.5f));
    LogoPiece p;
    p.picture = std::make_shared<LogoPicture>(logo_picture(texels.data(), w, h));
    p.m[0] = p.m[4] = 1, p.m[2] = (l + r) / 2, p.m[5] = (t + b) / 2;
    p.left = -(r - l) / 2, p.right = (r - l) / 2, p.top = -(b - t) / 2, p.bottom = (b - t) / 2;
    return p;
}

int main() {
    const auto clear = [](float x, float y) { return ink(x, y) ? 0x20808080u : 0x00808080u; };   // faint
    const auto solid = [](float x, float y) { return ink(x, y) ? 0xff302f2cu : 0xff0c0b0au; };   // opaque, dark
    const auto full = [](float, float) { return 0xffffffffu; };
    const auto grid = [](float x, float y) { return int(x) % 4 == 0 || int(y) % 4 == 0 ? 0xff000000u : 0u; };

    const LogoPiece one = piece(381, 300, 1181, 600, clear), emblem = piece(400, 310, 615, 570, clear),
                    letters = piece(615, 360, 1160, 550, clear), ground = piece(0, 0, 1600, 900, full), lines = piece(0, 0, 1600, 900, grid);
    const LogoPicture whole = find_logo({one});
    check(whole.width > 1440 && whole.width < 1520 && whole.height > 440 && whole.height < 500, "one picture with a clear edge");
    int most = 0;
    for (uint8_t v : whole.ink) most = std::max(most, int(v));
    check(most > 250, "faint ink comes out full");
    check(!find_logo({piece(381, 300, 1181, 600, solid)}).ink.empty(), "one opaque picture");
    const LogoPicture two = find_logo({ground, lines, emblem, letters, emblem});
    check(std::abs(two.width - whole.width) <= 4 && std::abs(two.height - whole.height) <= 4, "two pictures among others");
    check(find_logo({}).ink.empty() && find_logo({ground, lines}).ink.empty(), "nothing of it");
    check(find_logo({emblem}).ink.empty() && find_logo({letters}).ink.empty(), "one of the two is not enough");
    check(find_logo({piece(412, 322, 1150, 554, full)}).ink.empty(), "a dialog's box in the same place");
    check(find_logo({piece(412, 322, 1150, 554, [](float x, float y) { return x < 416 || x > 1146 || y < 326 || y > 550 ? ~0u : 0u; })}).ink.empty(),
          "a frame in the same place");
    // As the masks come: the boxes logged on a device, 0.8 texels per unit, and the plain block that they cut out.
    const auto mask = [&](float l, float t, float r, float b) {
        const int w = int(std::ceil(r * 0.8f)) - int(l * 0.8f), h = int(std::ceil(b * 0.8f)) - int(t * 0.8f);
        LogoPiece p;
        std::vector<uint32_t> texels;
        p.left = float(int(l * 0.8f)) / 0.8f, p.top = float(int(t * 0.8f)) / 0.8f;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) texels.push_back(clear(p.left + (float(x) + 0.5f) / 0.8f, p.top + (float(y) + 0.5f) / 0.8f));
        p.right = p.left + float(w) / 0.8f, p.bottom = p.top + float(h) / 0.8f;
        p.m[0] = p.m[4] = 1;
        p.picture = std::make_shared<LogoPicture>(logo_picture(texels.data(), w, h));
        return p;
    };
    const LogoPicture cut = find_logo({mask(403, 315, 621, 565), mask(590, 322, 1182, 558)});
    check(std::abs(cut.width - whole.width) <= 6 && std::abs(cut.height - whole.height) <= 6, "two masks");
    check(find_logo({piece(403, 315, 621, 565, full), piece(590, 322, 1182, 558, full)}).ink.empty(), "the blocks without them");
    LogoPiece small = one;
    small.m[0] = small.m[4] = 0.8f;
    check(find_logo({small}).ink.empty(), "another size");
    const float a[4] = {412, 322, 1150, 554}, b[4] = {0, 0, 200, 100}, c[4] = {700, 400, 712, 420};
    check(logo_spot(a) && !logo_spot(b) && !logo_spot(c), "where to look");
    return g_failed != 0;
}
