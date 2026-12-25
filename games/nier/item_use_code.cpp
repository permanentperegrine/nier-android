#include "item_use.h"

namespace nier::use {

namespace {

int64_t sign(uint64_t v, int bits) { return int64_t(v << (64 - bits)) >> (64 - bits); }

bool is_bl(uint32_t w) { return (w & 0xfc000000u) == 0x94000000u; }
bool is_b(uint32_t w) { return (w & 0xfc000000u) == 0x14000000u; }
uint64_t branch(uint64_t at, uint32_t w) { return at + uint64_t(sign(w & 0x03ffffffu, 26) * 4); }

// ADRP Xn, page + LDR Xt, [Xn, #imm]: the offset it loads from, 0 when the two are something else.
uint64_t loaded_from(uint64_t at, uint32_t adrp, uint32_t ldr) {
    if ((adrp & 0x9f000000u) != 0x90000000u || (ldr & 0xffc00000u) != 0xf9400000u || ((ldr >> 5) & 31) != (adrp & 31)) return 0;
    const uint64_t pages = (((adrp >> 5) & 0x7ffffu) << 2) | ((adrp >> 29) & 3u);
    return (at & ~0xfffull) + uint64_t(sign(pages, 21) * 4096) + (((ldr >> 10) & 0xfffu) << 3);
}

// Whether the instruction leaves a value in x2..x7: anything but stores, compares and branches.
bool writes_argument(uint32_t w) {
    const uint32_t rd = w & 31, group = (w >> 25) & 15;
    if (rd < 2 || rd > 7) return false;
    if ((group & 0b1110) == 0b1010) return false;                                       // branches
    if ((group & 0b0101) == 0b0100 && !(w & (3u << 22)) && !((w >> 26) & 1)) return false;  // stores of one register
    return true;
}

}  // namespace

bool find_code(const std::function<uint32_t(uint64_t)>& word, Code& out, const char*& why) {
    Code c;
    // The frame's update: tick(manager).
    constexpr uint64_t kFrame = 0x58e4dc;
    c.manager = loaded_from(kFrame, word(kFrame), word(kFrame + 4));
    if (!c.manager || (word(kFrame + 4) & 31) != 0 || !is_bl(word(kFrame + 8))) return why = "the frame's update", false;
    c.tick = branch(kFrame + 8, word(kFrame + 8));

    // The end of use(): add(manager in x20, item in w19, -1), return 1.
    constexpr uint64_t kTake = 0x64e21c;
    static const uint32_t take[4] = {0x12800002, 0xaa1403e0, 0x2a1303e1, 0};
    for (int k = 0; k < 3; k++)
        if (word(kTake + 4 * k) != take[k]) return why = "taking the item", false;
    if (!is_bl(word(kTake + 12)) || word(kTake + 16) != 0x52800033u) return why = "taking the item", false;

    // In use(): player(), then a test of what it returns.
    constexpr uint64_t kPlayer = 0x64df98;
    if (!is_bl(word(kPlayer)) || (word(kPlayer + 4) & 0xff00001fu) != 0xb4000000u) return why = "the player", false;
    c.player = branch(kPlayer, word(kPlayer));

    // The menu: use_entry(list, index), a small function that ends in a jump to use(manager, the entry's item).
    constexpr uint64_t kMenu = 0x71e94c;
    if (word(kMenu) != 0xaa1603e0u || word(kMenu + 4) != 0x2a1703e1u || !is_bl(word(kMenu + 8))) return why = "the menu", false;
    const uint64_t entry = branch(kMenu + 8, word(kMenu + 8));
    bool manager = false;
    for (uint64_t at = entry; at < entry + 24 * 4 && !c.use; at += 4) {
        const uint32_t w = word(at);
        if (is_bl(w)) return why = "the menu's entry calls something", false;
        if (writes_argument(w)) return why = "the menu's entry gives more than the item", false;
        for (uint64_t before = entry; before < at; before += 4)
            if ((w & 31) == 0 && loaded_from(before, word(before), w) == c.manager) manager = true;
        if (is_b(w) && branch(at, w) < kPlayer && branch(at, w) >= kPlayer - 0x1000) c.use = branch(at, w);
    }
    if (!c.use) return why = "the menu's entry", false;
    if (!manager) return why = "the menu's entry has another manager", false;

    // use() itself: the frame that its end takes down, and its two arguments kept where its end has them.
    if (word(c.use) != 0xd10103ffu) return why = "the start of use", false;
    bool x20 = false, w19 = false;
    for (uint64_t at = c.use; at < c.use + 32 * 4; at += 4) {
        const uint32_t w = word(at);
        if (is_bl(w)) break;
        x20 = x20 || w == 0xaa0003f4u;
        w19 = w19 || w == 0x2a0103f3u;
    }
    if (!x20 || !w19) return why = "the arguments of use", false;
    out = c;
    return true;
}

}  // namespace nier::use
