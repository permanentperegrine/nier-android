// games/nier/marker_quest_code.cpp:
//   g++ -std=c++20 -O2 -Igames/nier tests/marker_quest_test.cpp games/nier/marker_quest_code.cpp -o /tmp/marker_quest_test && /tmp/marker_quest_test
// With an argument: the code as lines of "offset word" (hex), taken from one's own game.
#include <cstdio>
#include <map>

#include "marker_quest.h"

using namespace nier::use;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

int main(int argc, char** argv) {
    check(quest_number(0x120) == 120 && quest_number(0x770) == 770 && quest_number(0x20) == 20, "its digits are decimal ones");
    check(quest_number(0) == kNoQuest && quest_number(0x12a) == kNoQuest && quest_number(0x1120) == kNoQuest && quest_number(~0u) == kNoQuest,
          "others are no quests");
    check(!marker_code_known([](uint64_t) { return 0u; }), "no other code is taken for it");
    if (argc > 1) {
        std::map<uint64_t, uint32_t> code;
        if (FILE* f = std::fopen(argv[1], "r")) {
            for (unsigned long long at, w; std::fscanf(f, "%llx %llx", &at, &w) == 2;) code[at] = uint32_t(w);
            std::fclose(f);
        }
        const auto word = [&](uint64_t at) { const auto w = code.find(at); return w == code.end() ? 0u : w->second; };
        check(marker_code_known(word), "the game's code");
        code[0x80b3a8] ^= 1 << 10;
        check(!marker_code_known(word), "but not with another word in it");
    }
    return g_failed != 0;
}
