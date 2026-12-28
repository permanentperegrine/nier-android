// games/nier/item_use_code.cpp on made-up code of the same shape as the game's:
//   g++ -std=c++20 -Wall -Wextra -Igames/nier tests/item_use_test.cpp games/nier/item_use_code.cpp -o /tmp/iut && /tmp/iut
#include <cstdio>
#include <map>
#include <utility>

#include "item_use.h"

int main() {
    std::map<uint64_t, uint32_t> code;
    auto word = [&](uint64_t at) { auto i = code.find(at); return i == code.end() ? 0u : i->second; };
    auto jump = [&](uint64_t at, uint64_t to, uint32_t op) { code[at] = op | (uint32_t(int64_t(to - at) / 4) & 0x3ffffffu); };
    auto load = [&](uint64_t at, uint64_t from, uint32_t reg = 0, uint64_t apart = 4) {  // adrp reg; ldr reg, [reg, #..]
        const uint64_t pages = (from >> 12) - (at >> 12);
        code[at] = 0x90000000u | uint32_t((pages & 3) << 29) | uint32_t(((pages >> 2) & 0x7ffff) << 5) | reg;
        code[at + apart] = 0xf9400000u | reg << 5 | reg | uint32_t((from & 0xfff) / 8 << 10);
    };
    constexpr uint32_t kBl = 0x94000000, kB = 0x14000000;
    constexpr uint64_t kManager = 0x12b5e00, kTick = 0x64bf2c, kPlayer = 0x5f5be0, kEntry = 0x654560,
                       kUse = 0x64dc60, kCanUse = 0x7208d4, kFlags = 0x12b5ba0;
    load(0x58e4dc, kManager), jump(0x58e4e4, kTick, kBl), jump(kTick, kTick + 4, kB);
    load(0x58f064, kFlags, 20, 12);
    code[0x64e21c] = 0x12800002, code[0x64e220] = 0xaa1403e0, code[0x64e224] = 0x2a1303e1, code[0x64e22c] = 0x52800033;
    jump(0x64e228, 0x64c4d8, kBl), jump(0x64df98, kPlayer, kBl), code[0x64df9c] = 0xb4000300;
    code[0x71e94c] = 0xaa1603e0, code[0x71e950] = 0x2a1703e1, jump(0x71e954, kEntry, kBl);
    jump(0x71e8a4, kCanUse, kBl), code[0x71e8a8] = 0x34000300, code[kCanUse + 20] = 0x2a0103f3;
    load(kEntry + 0x34, kManager), code[kEntry + 0x3c] = 0x1e2e1000, jump(kEntry + 0x44, kUse, kB);
    code[kUse] = 0xd10103ff, code[kUse + 0x24] = 0x4ea01c08, code[kUse + 0x28] = 0x2a0103f3, code[kUse + 0x2c] = 0xaa0003f4;

    int failed = 0;
    auto check = [&](const char* what, bool ok) { std::printf("%s: %s\n", ok ? "ok" : "FAILED", what), failed += !ok; };
    nier::use::Code c;
    const char* why = "";
    check("all found", nier::use::find_code(word, c, why) && c.tick == kTick + 4 && c.use == kUse && c.can_use == kCanUse &&
                           c.player == kPlayer && c.manager == kManager && c.flags == kFlags);
    auto refused = [&](const char* what, uint64_t at, uint32_t w) {
        const uint32_t kept = code[at];
        code[at] = w;
        nier::use::Code d;
        check(what, !nier::use::find_code(word, d, why) && !d.use);
        code[at] = kept;
    };
    refused("another factor", kEntry + 0x3c, 0x1e2c1000);
    refused("another manager", kEntry + 0x38, 0xf9400000);
    refused("no jump to use", kEntry + 0x44, kBl);
    refused("another frame in use", kUse, 0xd10143ff);
    refused("the item not kept", kUse + 0x28, 0xd503201f);
    refused("the manager not kept", kUse + 0x2c, 0xd503201f);
    refused("the menu does not ask", 0x71e8a4, 0xd503201f);
    refused("other flags", 0x58f070, 0xf9400000);
    check("the pause without the use", [&] { const uint32_t kept = std::exchange(code[kUse], 0); nier::use::Code d;
        const bool ok = !nier::use::find_code(word, d, why) && d.tick == kTick + 4 && d.flags == kFlags && !d.use;
        code[kUse] = kept; return ok; }());
    refused("another update", 0x58e4e4, 0xd503201f);
    refused("nothing where the item is taken", 0x64e21c, 0);
    // The frame's flags as recorded with the play stopped.
    using nier::use::load_flags;
    check("a save's load", load_flags(0x02000008, 0x04800000) && load_flags(0, 0x04a08000));
    check("a transport's", load_flags(0x00000008, 0x04a00000) && load_flags(0x02000008, 0x04a00000) && load_flags(0x00200000, 0x04a08000));
    check("not a pause, nor the way out of one", !load_flags(0x02000002, 0x04a00000) && !load_flags(2, 0x04a03000) &&
                                                     !load_flags(0, 0x04a06000) && !load_flags(0x02000000, 0x04800200));
    return failed != 0;
}
