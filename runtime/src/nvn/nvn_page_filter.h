// Which 4 KB pages a set of guest ranges touches, folded onto 64 MB: tells most ranges that meet none of them apart
// without a search. A yes has to be looked at exactly (another page may share the bit). Single threaded.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>

namespace nx::nvn {

class PageFilter {
public:
    void add(const uint8_t* p, uint64_t size) {
        if (!size) return;
        const uint64_t first = page(p), last = std::min(page(p + size - 1), first + kPages - 1);
        for (uint64_t k = first; k <= last; k++) bits_[k % kPages / 64] |= 1ull << k % 64;
    }
    // False: no range that was added has a byte in [p, p + size).
    bool may_meet(const uint8_t* p, uint64_t size) const {
        if (!size) return false;
        const uint64_t first = page(p), last = page(p + size - 1);
        if (last - first >= kMost) return true;  // not worth the walk
        for (uint64_t k = first; k <= last; k++)
            if (bits_[k % kPages / 64] >> k % 64 & 1) return true;
        return false;
    }
    void clear() { std::memset(bits_, 0, sizeof bits_); }

private:
    static constexpr uint64_t kPages = 16384, kMost = 64;
    static uint64_t page(const uint8_t* p) { return uint64_t(uintptr_t(p)) >> 12; }
    uint64_t bits_[kPages / 64] = {};
};

}  // namespace nx::nvn
