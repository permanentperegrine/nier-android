// Finds its way in a module's machine code without symbols: where its functions begin, what they call, which texts they
// name. For the recording of what the game itself does (guest_profile.cpp). Pure: tests/guest_code_test.cpp.
#pragma once

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace nx {

class GuestCode {
public:
    // `text` as loaded at `base`; `pointers`: the module's constant and initialised data (tables of functions).
    GuestCode(uint64_t base, const uint32_t* text, size_t words, const std::vector<std::pair<const uint64_t*, size_t>>& pointers)
        : base_(base), text_(text), words_(words) {
        starts_.push_back(base);
        for (size_t k = 0; k < words; k++)
            if ((text[k] & 0xfc000000u) == 0x94000000u) add(target(k));
        for (const auto& [p, n] : pointers)
            for (size_t k = 0; k < n; k++) add(p[k]);
        std::sort(starts_.begin(), starts_.end());
        starts_.erase(std::unique(starts_.begin(), starts_.end()), starts_.end());
    }

    bool has(uint64_t a) const { return a >= base_ && a < base_ + words_ * 4; }

    // The function around an address: the last known beginning before it (0: not in this module). One that nothing calls
    // by address counts to the one before it.
    uint64_t start(uint64_t a) const { return has(a) ? *std::prev(std::upper_bound(starts_.begin(), starts_.end(), a)) : 0; }
    uint64_t end(uint64_t a) const {
        const auto it = std::upper_bound(starts_.begin(), starts_.end(), a);
        return it == starts_.end() ? base_ + words_ * 4 : *it;
    }

    std::set<uint64_t> callees(uint64_t from, uint64_t to) const {
        std::set<uint64_t> out;
        for (size_t k = index(from); k < index(to); k++)
            if ((text_[k] & 0xfc000000u) == 0x94000000u && has(target(k))) out.insert(target(k));
        return out;
    }

    // Addresses made with adrp + add (texts, tables, globals), in order, each once.
    std::vector<uint64_t> addresses(uint64_t from, uint64_t to) const {
        uint64_t page[32] = {};
        std::vector<uint64_t> out;
        for (size_t k = index(from); k < index(to); k++) {
            const uint32_t w = text_[k];
            if ((w & 0x9f000000u) == 0x90000000u) {
                const int64_t imm = int64_t(int32_t(((w >> 5 & 0x7ffff) << 2 | (w >> 29 & 3)) << 11)) >> 11;
                page[w & 31] = ((base_ + k * 4) & ~4095ull) + uint64_t(imm * 4096);
            } else if ((w & 0xffc00000u) == 0x91000000u && page[w >> 5 & 31]) {
                const uint64_t a = page[w >> 5 & 31] + (w >> 10 & 4095);
                if (std::find(out.begin(), out.end(), a) == out.end()) out.push_back(a);
            }
        }
        return out;
    }

private:
    size_t index(uint64_t a) const { return a <= base_ ? 0 : std::min(size_t((a - base_) / 4), words_); }
    uint64_t target(size_t k) const { return base_ + k * 4 + uint64_t(int64_t(int32_t(text_[k] << 6)) >> 4); }
    void add(uint64_t a) {
        if (has(a) && !(a & 3)) starts_.push_back(a);
    }
    uint64_t base_;
    const uint32_t* text_;
    size_t words_;
    std::vector<uint64_t> starts_;
};

// The text at p, at most `most` characters, when it is one (4 or more printable characters and a zero).
inline std::string text_at(const char* p, size_t most) {
    size_t n = 0;
    while (n < most && p[n] >= 32 && p[n] < 127) n++;
    return n >= 4 && (n == most || !p[n]) ? std::string(p, n) : std::string();
}

}  // namespace nx
