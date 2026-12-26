// games/nier/map_store.cpp on lists put together here:
//   g++ -std=c++20 -O2 -Igames/nier tests/map_store_test.cpp games/nier/map_store.cpp -o /tmp/map_store_test && /tmp/map_store_test
// With an argument: the map's code as lines of "offset word" (hex), taken from one's own game.
#include <cstdio>
#include <cstring>
#include <map>

#include "map_store.h"

using namespace nier::live;

static int g_failed = 0;
static void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed += !ok;
}

int main(int argc, char** argv) {
    const uint64_t address = 0x4001a00000;
    std::vector<uint8_t> data(kStoreSize);
    const auto put = [&](uint64_t at, auto v) { std::memcpy(&data[at], &v, sizeof v); };
    for (int l = 0; l < kStoreLists; l++) {
        const uint32_t at = kStoreOffsets[l];
        put(at, uint64_t(1)), put(at + 8, address + at + 0x20), put(at + 16, uint64_t(l == 7 ? 150 : l)), put(at + 24, uint64_t(150));
        for (uint32_t k = 0; k < (l == 7 ? 150u : uint32_t(l)); k++) {
            const uint32_t e = at + 0x20 + 0x30 * k;
            put(e, float(l)), put(e + 8, float(k)), put(e + 16, uint32_t(1000 + k)), put(e + 0x20, uint32_t(1)), put(e + 0x2c, uint32_t(k == 1));
        }
    }
    std::vector<StoredMarker> out;
    check(read_map_store(address, data.data(), false, 0, out) && out.size() == 21 + 150 - 6 && out.back().list == 7 && out.back().z == 149, "the entries of one world");
    check(out[out.size() - 1].kind() == out[out.size() - 2].kind() && out[out.size() - 1].id() != out[out.size() - 2].id(), "two of a kind");
    check(read_map_store(address, data.data(), true, 0, out) && out.size() == 6, "and those of the other");
    check(read_map_store(address, data.data(), false, 0x80000000u >> 9, out) && out.size() == 21 + 150 - 6 - 3, "a kind that the player took off the map");
    put(kStoreOffsets[7] + 0x20 + 0x20, uint32_t(0));
    check(read_map_store(address, data.data(), false, 0, out) && out.size() == 21 + 150 - 6 - 1, "an entry that is off");
    put(kStoreOffsets[3] + 16, uint64_t(151));
    check(!read_map_store(address, data.data(), false, 0, out), "something else is no list");

    if (argc > 1) {
        std::map<uint64_t, uint32_t> code;
        FILE* f = std::fopen(argv[1], "r");
        unsigned long long at;
        unsigned w;
        while (f && std::fscanf(f, "%llx %x", &at, &w) == 2) code[at] = w;
        MapStore s;
        const char* why = "";
        const bool ok = find_map_store([&](uint64_t a) { return code.count(a) ? code[a] : 0; }, s, why);
        std::printf("lists %llx flags %llx %s\n", (unsigned long long)s.lists, (unsigned long long)s.flags, why);
        check(ok && s.lists == 0x12bac98 && s.flags == 0x12b5ba0 && s.options == 0x12b5d10, "the game's code");
        code[0x80b9c8] ^= 1;
        check(!find_map_store([&](uint64_t a) { return code.count(a) ? code[a] : 0; }, s, why), "other code is not taken");
    }
    std::printf("%s\n", g_failed ? "FAILED" : "all passed");
    return g_failed != 0;
}
