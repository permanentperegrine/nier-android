#include "achievement_scan.h"

namespace nier::achievements {

namespace {

constexpr size_t kBack = 12;  // instructions in which the number is set before the call

// The number that the instructions before the one at `k` put in the register, or -1.
int number_before(const uint32_t* text, size_t k, uint32_t reg) {
    for (size_t n = 1; n <= kBack && n <= k; n++) {
        const uint32_t w = text[k - n];
        if ((w & 0xffe0001fu) == (0x52800000u | reg)) return int(w >> 5 & 0xffff);  // mov wN, #number
        if (w == (0x2a1f03e0u | reg)) return 0;                                       // mov wN, wzr
        // Another call, a jump or an end: what comes before need not have run. A condition that goes on here is fine.
        const uint32_t top = w >> 26;
        if (top == 0x25 || top == 0x05 || (w & 0xfe000000u) == 0xd6000000u) return -1;
        // Anything else that may write the register: the loads and the arithmetic have it in the lowest bits. Stores, compares
        // and branches have something else there and are taken for writes as well, which only loses a number.
        if ((w & 31) == reg) return -1;
    }
    return -1;
}

}  // namespace

std::vector<Site> find_sites(uint64_t base, const uint32_t* text, size_t words, const std::vector<Target>& targets) {
    std::vector<Site> out;
    for (size_t k = 0; k < words; k++) {
        const uint32_t w = text[k], top = w >> 26;
        if (top != 0x25 && top != 0x05) continue;
        const uint64_t at = base + 4 * k, to = at + uint64_t(int64_t(int32_t(w << 6)) >> 4);
        for (const Target& t : targets)
            if (t.function == to) out.push_back({at, to, number_before(text, k, uint32_t(t.argument))});
    }
    return out;
}

}  // namespace nier::achievements
