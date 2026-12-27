// StateTable (runtime/src/nvn/nvn_state_table.h): the driver's answer every time, few questions, and silence once it was wrong.
#include <cstdio>
#include <random>

#include "nvn/nvn_state_table.h"

struct Info {
    uint32_t a = 0, b = 0;
    bool operator==(const Info&) const = default;
};

int main() {
    int failures = 0;
    std::mt19937 rng(1);
    {
        nx::nvn::StateTable<Info, 8> t;
        uint64_t asked = 0;
        for (int k = 0; k < 200000; k++) {
            const uint64_t state = rng() % 60 * 0x100000001ull;
            const Info i = t.get(&state, [&] { return asked++, Info{uint32_t(state), uint32_t(state >> 32) + 7}; });
            failures += i.a != uint32_t(state) || i.b != uint32_t(state >> 32) + 7;
        }
        std::printf("%llu of 200000 asked\n", (unsigned long long)asked);
        failures += t.wrong || asked > 60000 || t.hits + t.misses != 200000;
    }
    {  // a field that the bytes do not have
        nx::nvn::StateTable<Info, 4> t;
        uint32_t state = 5, other = 1;
        const auto ask = [&] { return t.get(&state, [&] { return Info{state, other}; }); };
        for (int k = 0; k < 100; k++) ask();
        other = 2;
        for (int k = 0; k < 256; k++) ask();
        failures += !t.wrong || ask().b != 2;
    }
    std::printf("%d failed\n", failures);
    return failures != 0;
}
