// games/nier/item_use_code.cpp on made-up code of the same shape as the game's:
//   g++ -std=c++20 -Wall -Wextra -Igames/nier tests/item_use_test.cpp games/nier/item_use_code.cpp -o /tmp/iut && /tmp/iut
#include <cstdio>
#include <map>

#include "item_use.h"

int main() {
    std::map<uint64_t, uint32_t> code;
    auto word = [&](uint64_t at) { auto i = code.find(at); return i == code.end() ? 0u : i->second; };
    auto jump = [&](uint64_t at, uint64_t to, uint32_t op) { code[at] = op | (uint32_t(int64_t(to - at) / 4) & 0x3ffffffu); };
    auto load = [&](uint64_t at, uint64_t from) {  // adrp x0; ldr x0, [x0, #..]
        const uint64_t pages = (from >> 12) - (at >> 12);
        code[at] = 0x90000000u | uint32_t((pages & 3) << 29) | uint32_t(((pages >> 2) & 0x7ffff) << 5);
        code[at + 4] = 0xf9400000u | uint32_t((from & 0xfff) / 8 << 10);
    };
    constexpr uint32_t kBl = 0x94000000, kB = 0x14000000;
    constexpr uint64_t kManager = 0x12b5e00, kTick = 0x64bf2c, kPlayer = 0x5f5be0, kEntry = 0x654560, kUse = 0x64dc00;
    load(0x58e4dc, kManager), jump(0x58e4e4, kTick, kBl);
    code[0x64e21c] = 0x12800002, code[0x64e220] = 0xaa1403e0, code[0x64e224] = 0x2a1303e1, code[0x64e22c] = 0x52800033;
    jump(0x64e228, 0x64c4d8, kBl), jump(0x64df98, kPlayer, kBl), code[0x64df9c] = 0xb4000300;
    code[0x71e94c] = 0xaa1603e0, code[0x71e950] = 0x2a1703e1, jump(0x71e954, kEntry, kBl);
    code[kEntry] = 0xb861d801, load(kEntry + 4, kManager), jump(kEntry + 12, kUse, kB);
    code[kUse] = 0xd10103ff, code[kUse + 4] = 0x2a0103f3, code[kUse + 8] = 0xaa0003f4, jump(kUse + 12, kPlayer, kBl);

    int failed = 0;
    auto check = [&](const char* what, bool ok) { std::printf("%s: %s\n", ok ? "ok" : "FAILED", what), failed += !ok; };
    nier::use::Code c;
    const char* why = "";
    check("all found", nier::use::find_code(word, c, why) && c.tick == kTick && c.use == kUse && c.player == kPlayer && c.manager == kManager);
    auto refused = [&](const char* what, uint64_t at, uint32_t w) {
        const uint32_t kept = code[at];
        code[at] = w;
        nier::use::Code d;
        check(what, !nier::use::find_code(word, d, why) && !d.use);
        code[at] = kept;
    };
    refused("a third argument", kEntry, 0x52800022);
    refused("another manager", kEntry + 8, 0xf9400000);
    refused("a call in the entry", kEntry, kBl);
    refused("another frame in use", kUse, 0xd10143ff);
    refused("the item not kept", kUse + 4, 0xd503201f);
    refused("the manager not kept", kUse + 8, 0xd503201f);
    refused("another update", 0x58e4e4, 0xd503201f);
    refused("nothing where the item is taken", 0x64e21c, 0);
    return failed != 0;
}
