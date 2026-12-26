#include "gear.h"

#include <algorithm>
#include <cstring>

namespace nier::live {

namespace {

constexpr uint32_t kWeapons = 0x31d70, kWeaponSize = 20, kWeaponSlots = 80;    // id, level, new, its story new, defeated
constexpr uint32_t kPrograms = 0x323b4, kProgramSize = 8, kProgramSlots = 32;  // id, level
constexpr uint32_t kLoadout = 0x324b4;
constexpr uint32_t kChips = 0x324bc, kChipSize = 48, kChipSlots = 300;  // row, id, kind, level, cost, place in each loadout
constexpr uint32_t kSets = 0x386f4, kSetsSize = 20;                     // four weapons and a number that is not known

bool in(uint32_t v, uint32_t from, uint32_t to) { return v >= from && v < to; }

int64_t sign(uint64_t v, int bits) { return int64_t(v << (64 - bits)) >> (64 - bits); }

}  // namespace

bool read_gear(const std::function<uint32_t(uint32_t)>& word, Gear& out) {
    Gear g;
    for (uint32_t k = 0; k < kWeaponSlots; k++) {
        const uint32_t at = kWeapons + k * kWeaponSize, id = word(at), level = word(at + 4);
        if (id == kNone) continue;
        if (!in(id, 1000, 2000) || !in(level, 1, 5)) return false;
        g.weapons.push_back({id, level});
    }
    for (uint32_t k = 0; k < kProgramSlots; k++) {
        const uint32_t at = kPrograms + k * kProgramSize, id = word(at), level = word(at + 4);
        if (id == kNone) continue;
        if (!in(id, 2000, 3000) || level > 10) return false;
        g.programs.push_back({id, level});
    }
    g.loadout = word(kLoadout);
    if (g.loadout > 2) return false;
    for (uint32_t k = 0; k < kChipSlots; k++) {
        const uint32_t at = kChips + k * kChipSize, id = word(at + 4);
        if (id == kNone) continue;
        Gear::Chip c{id, word(at + 12), word(at + 16), {}};
        if (!in(id, 3000, 4000) || c.level > 8 || c.cost > 200) return false;
        for (uint32_t j = 0; j < 3; j++) c.in[j] = word(at + 20 + 4 * j) != kNone;
        g.chips.push_back(c);
    }
    for (uint32_t who = 0; who < 2; who++)
        for (uint32_t k = 0; k < 4; k++) {
            const uint32_t id = word(kSets + who * kSetsSize + 4 * k);
            if (id != kNone && id != 0 && !in(id, 1000, 2000)) return false;
            g.sets[who].weapon[k / 2][k % 2] = id == kNone ? 0 : id;
        }
    out = std::move(g);
    return true;
}

namespace {

bool is_ret(uint32_t w) { return w == 0xd65f03c0u; }
bool is_br(uint32_t w) { return (w & 0xfffffc1fu) == 0xd61f0000u; }
bool is_b(uint32_t w) { return (w & 0xfc000000u) == 0x14000000u; }
bool ends(uint32_t w) { return is_ret(w) || is_br(w) || is_b(w) || w == 0; }
// SUB SP, SP, #n; STP .., [SP, #-n]!; STR .., [SP, #-n]!
bool begins(uint32_t w) {
    return (w & 0xff8003ffu) == 0xd10003ffu || (w & 0x3be003e0u) == 0x29a003e0u || (w & 0xfff00fe0u) == 0xf8100fe0u;
}

// Where a branch goes, 0: none. Calls are not branches here.
uint64_t branch_to(uint64_t at, uint32_t w) {
    if (is_b(w)) return at + uint64_t(sign(w & 0x03ffffffu, 26) * 4);
    if ((w & 0xff000010u) == 0x54000000u || (w & 0x7e000000u) == 0x34000000u) return at + uint64_t(sign(w >> 5 & 0x7ffffu, 19) * 4);
    if ((w & 0x7e000000u) == 0x36000000u) return at + uint64_t(sign(w >> 5 & 0x3fffu, 14) * 4);
    return 0;
}

constexpr uint64_t kLongest = 0x6000;

}  // namespace

Range find_function(const std::function<uint32_t(uint64_t)>& word, uint64_t address, bool inside) {
    uint64_t from = address & ~3ull;
    if (inside) {
        const uint64_t least = from > kLongest ? from - kLongest : 0;
        while (from > least && !(begins(word(from)) && ends(word(from - 4)))) from -= 4;
        if (from <= least) return {};
    }
    if (!word(from)) return {};
    uint64_t furthest = from;
    bool table = false;  // it has a switch, whose cases no branch leads to
    for (uint64_t at = from; at < from + kLongest; at += 4) {
        const uint32_t w = word(at);
        if (!w && at > furthest) return {from, at};
        const uint64_t to = branch_to(at, w);
        // A jump far away is a call at the end.
        if (to > at && to < from + kLongest && !(is_b(w) && to > at + 0x2000)) furthest = std::max(furthest, to);
        table |= is_br(w);
        if (ends(w) && at >= furthest && (!table || !word(at + 4) || begins(word(at + 4)))) return {from, at + 4};
    }
    return {from, from + kLongest};
}

std::vector<uint64_t> calls_of(const std::function<uint32_t(uint64_t)>& word, Range f) {
    std::vector<uint64_t> out;
    for (uint64_t at = f.from; at < f.to; at += 4) {
        const uint32_t w = word(at);
        const bool call = (w & 0xfc000000u) == 0x94000000u;
        if (!call && !is_b(w)) continue;
        const uint64_t to = at + uint64_t(sign(w & 0x03ffffffu, 26) * 4);
        if ((call || !f.has(to)) && std::find(out.begin(), out.end(), to) == out.end()) out.push_back(to);
    }
    return out;
}

std::vector<std::pair<uint32_t, uint64_t>> find_stores(Range text, const std::vector<uint32_t>& offsets) {
    std::vector<std::pair<uint32_t, uint64_t>> out;
    const auto wanted = [&](uint32_t v) { return std::find(offsets.begin(), offsets.end(), v) != offsets.end(); };
    each_block(text, 0, [&](uint64_t base, const uint8_t* p, size_t n) {
        for (size_t k = 0; k + 4 <= n; k += 4) {
            uint32_t w;
            std::memcpy(&w, p + k, 4);
            uint32_t offset;
            if ((w & 0xffc00000u) == 0xb9000000u) offset = (w >> 10 & 0xfffu) * 4;         // STR Wt, [Xn, #]
            else if ((w & 0xffe00000u) == 0x52800000u) offset = w >> 5 & 0xffffu;          // MOVZ Wd, #
            else continue;
            if (wanted(offset)) out.push_back({offset, base + k});
        }
        return true;
    });
    return out;
}

}  // namespace nier::live
