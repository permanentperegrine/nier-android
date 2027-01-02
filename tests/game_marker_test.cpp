// games/nier/game_marker_code.cpp:
//   g++ -std=c++20 -O2 -Igames/nier tests/game_marker_test.cpp games/nier/game_marker_code.cpp -o /tmp/game_marker_test && /tmp/game_marker_test
// With an argument: the code as lines of "offset word" (hex), taken from one's own game.
#include <cstdio>
#include <map>

#include "game_marker.h"

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

int main(int argc, char** argv) {
    using nier::use::game_marker_code_known;
    check(!game_marker_code_known([](uint64_t) { return 0u; }), "no other code is taken for it");
    if (argc > 1) {
        std::map<uint64_t, uint32_t> code;
        if (FILE* f = std::fopen(argv[1], "r")) {
            for (unsigned long long at, w; std::fscanf(f, "%llx %llx", &at, &w) == 2;) code[at] = uint32_t(w);
            std::fclose(f);
        }
        const auto word = [&](uint64_t at) { const auto w = code.find(at); return w == code.end() ? 0u : w->second; };
        check(game_marker_code_known(word), "the game's code");
        code[0x61ae54] ^= 1;
        check(!game_marker_code_known(word), "but not with another word in it");
    }
    return g_failed != 0;
}
