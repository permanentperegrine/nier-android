// The search for the calls that unlock achievements, in a few hand-made instructions.
#include "achievement_scan.h"

#include <cstdio>

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failures++; \
    } while (0)

int main() {
    constexpr uint64_t kBase = 0x4000000000;
    std::vector<uint32_t> text(256, 0xd503201f);
    const auto bl = [](int from, int to) { return 0x94000000u | (uint32_t(to - from) & 0x3ffffff); };
    const auto b = [](int from, int to) { return 0x14000000u | (uint32_t(to - from) & 0x3ffffff); };
    const auto mov = [](uint32_t reg, uint32_t n) { return 0x52800000u | n << 5 | reg; };
    text[10] = mov(0, 37), text[11] = bl(11, 200);                       // the plain case, forwards
    text[20] = mov(2, 39), text[21] = mov(1, 5), text[22] = b(22, 201);  // the other function's third argument, as a jump
    text[30] = mov(0, 7), text[31] = bl(31, 5), text[32] = bl(32, 200);  // set before another call: not known
    text[40] = 0x2a1f03e0u, text[41] = bl(41, 200);                      // zero
    text[50] = mov(0, 3), text[51] = 0x2a1403e0u, text[52] = bl(52, 200);  // mov w0, w20 after it
    text[210] = mov(0, 9), text[211] = bl(211, 200);                     // backwards
    text[220] = bl(220, 199);                                            // something else
    const auto at = [&](int n) { return kBase + uint64_t(n) * 4; };
    const auto s = nier::achievements::find_sites(kBase, text.data(), text.size(), {{at(200), 0}, {at(201), 2}});
    CHECK(s.size() == 6);
    if (s.size() == 6) {
        CHECK(s[0].at == at(11) && s[0].to == at(200) && s[0].number == 37);
        CHECK(s[1].at == at(22) && s[1].to == at(201) && s[1].number == 39);
        CHECK(s[2].number == -1 && s[3].number == 0 && s[4].number == -1);
        CHECK(s[5].at == at(211) && s[5].number == 9);
    }
    if (!failures) std::printf("achievement_scan: ok\n");
    return failures != 0;
}
