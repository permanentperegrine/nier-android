// When the second screen takes the game for rolling its credits (games/nier/credits.h). With the main module of update
// 1.0.3, unpacked, as an argument: also whether its code is the one that credits_code.cpp knows.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

#include "credits.h"

int main(int argc, char** argv) {
    int failed = 0;
    auto check = [&](const char* what, bool ok) { std::printf("%s: %s\n", ok ? "ok" : "FAILED", what), failed += !ok; };
    constexpr uint32_t kPlay = 0x200, kMenu = 0xf00, kEnding = 0xf10, kOther = 0xf60;

    nier::use::Credits c;
    check("none in play", !c.take(false, kPlay));
    check("the part of an ending, before they start", !c.take(false, kEnding));
    check("they roll", c.take(true, kEnding) && c.take(true, kEnding));
    check("the main menu after them", !c.take(false, kMenu));
    check("those of an ending in the middle of the play", c.take(true, kPlay) && !c.take(false, kPlay));

    check("the other part's", !c.take(false, kOther) && c.take(true, kOther));
    check("which leaves the word as it is: not the main menu, nor the play", !c.take(true, kMenu) && !c.take(true, kPlay));
    check("an ending after that", c.take(true, kEnding));
    check("then all is as before", !c.take(false, kEnding) && !c.take(false, kMenu) && c.take(true, kPlay));

    check("no code", !nier::use::credits_code_known([](uint64_t) { return 0u; }));
    if (argc > 1) {
        std::ifstream f(argv[1], std::ios::binary);
        std::string m{std::istreambuf_iterator<char>(f), {}};
        auto word = [&](uint64_t at) { uint32_t w = 0; if (at + 4 <= m.size()) std::memcpy(&w, m.data() + at, 4); return w; };
        check("update 1.0.3's code", nier::use::credits_code_known(word));
        check("another one", !nier::use::credits_code_known([&](uint64_t at) { return word(at) ^ (at == 0x82796c); }));
    }
    return failed != 0;
}
