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

}  // namespace

bool find_code(const std::function<uint32_t(uint64_t)>& word, Code& out, const char*& why) {
    Code c;
    // The frame's update: tick(manager).
    constexpr uint64_t kFrame = 0x58e4dc;
    c.manager = loaded_from(kFrame, word(kFrame), word(kFrame + 4));
    if (!c.manager || (word(kFrame + 4) & 31) != 0 || !is_bl(word(kFrame + 8))) return why = "the frame's update", false;
    c.tick = branch(kFrame + 8, word(kFrame + 8));
    if (is_b(word(c.tick))) c.tick = branch(c.tick, word(c.tick));  // only a jump to it, which cannot be hooked

    // The frame's flags, by which it leaves that update out.
    constexpr uint64_t kFlags = 0x58f064;
    c.flags = loaded_from(kFlags, word(kFlags), word(kFlags + 12));
    if (!c.flags || (word(kFlags + 12) & 31) != 20) return why = "the frame's flags", false;

    out = c;  // enough for paused(), whatever becomes of the rest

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

    // The menu: can_use(-, item) before it offers "Use"; then use_entry(list, index), which ends in a jump to
    // use(manager, item, 1.0f).
    constexpr uint64_t kAsk = 0x71e8a4, kMenu = 0x71e94c;
    if (!is_bl(word(kAsk)) || (word(kAsk + 4) & 0xff00001fu) != 0x34000000u) return why = "the menu's question", false;
    c.can_use = branch(kAsk, word(kAsk));
    if (word(c.can_use + 20) != 0x2a0103f3u) return why = "the arguments of can_use", false;
    if (word(kMenu) != 0xaa1603e0u || word(kMenu + 4) != 0x2a1703e1u || !is_bl(word(kMenu + 8))) return why = "the menu", false;
    const uint64_t entry = branch(kMenu + 8, word(kMenu + 8)), last = entry + 0x34;
    if (loaded_from(last, word(last), word(last + 4)) != c.manager || (word(last + 4) & 31) != 0)
        return why = "the menu's entry has another manager", false;
    if (word(last + 8) != 0x1e2e1000u || !is_b(word(last + 16))) return why = "the menu's entry", false;
    c.use = branch(last + 16, word(last + 16));

    // use() itself: the frame that its end takes down, and its three arguments kept where the rest has them.
    static const uint32_t kept[3] = {0x4ea01c08, 0x2a0103f3, 0xaa0003f4};
    if (word(c.use) != 0xd10103ffu) return why = "the start of use", false;
    for (int k = 0; k < 3; k++)
        if (word(c.use + 0x24 + 4 * k) != kept[k]) return why = "the arguments of use", false;
    out = c;
    return true;
}

}  // namespace nier::use
