// PageFilter (nvn_page_filter.h): never a no for a range that meets one that was added; mostly a no for the others.
#include "nvn_page_filter.h"

#include <cstdio>
#include <random>
#include <utility>
#include <vector>

int main() {
    std::mt19937_64 rng(1);
    nx::nvn::PageFilter filter;
    int wrong = 0, no = 0, apart = 0;
    const auto at = [](uint64_t a) { return reinterpret_cast<const uint8_t*>(uintptr_t(0x7000000000ull + a)); };
    for (int round = 0; round < 300; round++) {
        filter.clear();
        std::vector<std::pair<uint64_t, uint64_t>> added;
        for (int k = 0; k < 20; k++) {
            // One in 50 is larger than what the filter folds onto.
            const uint64_t size = rng() % 50 ? 1 + rng() % 200000 : (64ull << 20) + rng() % 100000;
            if (round % 10 && size > 200000) continue;
            added.push_back({rng() % (1ull << 30), size});
            filter.add(at(added.back().first), size);
        }
        for (int k = 0; k < 3000; k++) {
            const auto& near = added[rng() % added.size()];
            const uint64_t size = 1 + (k % 7 ? rng() % 8000 : rng() % 600000);
            uint64_t from = k % 2 ? rng() % (1ull << 30) : near.first + rng() % (near.second + 1);
            if (k % 5 == 0) from = near.first >= size ? near.first - size + k % 2 : 0;  // just before it, or its first byte
            bool meets = false;
            for (const auto& [lo, n] : added) meets |= from < lo + n && from + size > lo;
            const bool may = filter.may_meet(at(from), size);
            if (meets && !may) wrong++;
            if (!meets && round % 10) apart++, no += !may;
        }
    }
    if (filter.may_meet(at(0), 0)) wrong++;
    std::printf("page filter: %d wrong, %.0f%% of the ranges apart told apart\n", wrong, 100.0 * no / apart);
    return wrong || no * 2 < apart;
}
