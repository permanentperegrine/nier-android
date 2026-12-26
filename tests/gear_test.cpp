// games/nier/gear.cpp on a save's block and on code, both made up here.
//   g++ -std=c++20 -O2 -Igames/nier tests/gear_test.cpp games/nier/gear.cpp games/nier/live_scan.cpp -o /tmp/gear_test
#include <cstdio>
#include <vector>

#include "gear.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    g_failed += !ok;
}

int main() {
    std::vector<uint32_t> w((kGearTo - kGearFrom) / 4, 0);
    auto at = [&](uint32_t offset) -> uint32_t& { return w.at((offset - kGearFrom) / 4); };
    auto word = [&](uint32_t offset) { return at(offset); };
    for (uint32_t k = 0; k < 80; k++) at(0x31d70 + 20 * k) = kNone, at(0x31d74 + 20 * k) = 1;
    for (uint32_t k = 0; k < 32; k++) at(0x323b4 + 8 * k) = kNone, at(0x323b8 + 8 * k) = 1;
    for (uint32_t k = 0; k < 300; k++)
        for (uint32_t j = 0; j < 11; j++) at(0x324bc + 48 * k + 4 * j) = j == 4 ? 0 : kNone;
    Gear g;
    check(read_gear(word, g) && g.weapons.empty() && g.programs.empty() && g.chips.empty() && g.loadout == 0, "a new game's");

    at(0x31dfc) = 1070, at(0x31e00) = 3;
    at(0x323bc) = 2001, at(0x323c0) = 2;
    at(0x324b4) = 1;
    const uint32_t chip[8] = {300, 3348, 53, 2, 13, 14, kNone, 0};
    for (uint32_t j = 0; j < 8; j++) at(0x324bc + 48 * 5 + 4 * j) = chip[j];
    at(0x386f4) = 1070, at(0x38700) = 1070;
    at(0x38708) = 1071, at(0x3870c) = kNone;
    check(read_gear(word, g), "a played one's");
    check(g.weapons == std::vector<Gear::Weapon>{{1070, 3}} && g.programs == std::vector<Gear::Program>{{2001, 2}} && g.loadout == 1, "weapons, programs, the loadout");
    check(g.chips.size() == 1 && g.chips[0] == Gear::Chip{3348, 2, 13, {true, false, true}}, "a chip that two loadouts have");
    check(g.sets[Gear::kOthers] == Gear::Sets{{{1070, 0}, {0, 1070}}} && g.sets[Gear::kNines] == Gear::Sets{{{1071, 0}, {0, 0}}}, "the sets");
    check(name_number(1070) == 1070 && name_number(2001) == 1 && name_number(3338) == 338, "the names' numbers");

    const auto refused = [&](uint32_t offset, uint32_t value) {
        const uint32_t before = at(offset);
        at(offset) = value;
        Gear left = g;
        const bool ok = !read_gear(word, left) && left == g;
        at(offset) = before;
        return ok;
    };
    check(refused(0x31dfc, 5) && refused(0x31e00, 9) && refused(0x323bc, 1070) && refused(0x324b4, 3) && refused(0x386f4, 12), "another block is refused");

    // A function with a branch over its first RET, another one behind it, and one that ends in a jump to the first.
    std::vector<uint32_t> code(0x4000, 0);
    const uint64_t base = 0x100000;
    auto put = [&](size_t k, std::vector<uint32_t> v) { std::copy(v.begin(), v.end(), code.begin() + long(k)); };
    put(0x1000, {0xa9bf7bfd, 0x910003fd, 0x34000080, 0x94000fff, 0xa8c17bfd, 0xd65f03c0, 0x52800020, 0xa8c17bfd, 0xd65f03c0,
                 0xd10083ff, 0x910083ff, 0x17fffff5});
    put(0x2002, {0xd65f03c0});
    auto instruction = [&](uint64_t a) { return a >= base && (a - base) / 4 < code.size() ? code[(a - base) / 4] : 0; };
    const Range f = find_function(instruction, base + 0x4000, false), last = find_function(instruction, base + 0x4028, true);
    check(f.from == base + 0x4000 && f.to == base + 0x4024, "a function ends behind its last RET");
    check(find_function(instruction, base + 0x4018, true).from == f.from, "and is found from inside");
    check(calls_of(instruction, f) == std::vector<uint64_t>{base + 0x8008}, "what it calls");
    check(last.from == base + 0x4024 && last.to == base + 0x4030 && calls_of(instruction, last) == std::vector<uint64_t>{base + 0x4000}, "a jump at the end is a call");

    const uint32_t stores[4] = {0xb91f4801, 0xb95f4801, 0x5283e900, 0x52800000};  // STR W1, [X0, #0x1f48]; LDR; MOVZ W0, #0x1f48; MOVZ W0, #0
    const uint64_t a = reinterpret_cast<uint64_t>(stores);
    const auto found = find_stores({a, a + sizeof stores}, {0x1f48});
    check(found.size() == 2 && found[0].second == a && found[1].second == a + 8, "stores at an offset, and the offset itself");

    std::printf("%d failed\n", g_failed);
    return g_failed != 0;
}
