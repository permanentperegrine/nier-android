#include "map_store.h"

#include <cmath>
#include <cstring>

namespace nier::live {

namespace {

constexpr uint32_t kEntry = 0x30, kHead = 0x20;

// ADRP Xn, page ... LDR Xt, [Xn, #imm]: the offset it loads from, 0 when the two are something else.
uint64_t loaded_from(uint64_t at, uint32_t adrp, uint32_t ldr) {
    if ((adrp & 0x9f000000u) != 0x90000000u || (ldr & 0xffc00000u) != 0xf9400000u || ((ldr >> 5) & 31) != (adrp & 31)) return 0;
    const uint64_t pages = (((adrp >> 5) & 0x7ffffu) << 2) | ((adrp >> 29) & 3u);
    return (at & ~0xfffull) + uint64_t(int64_t(pages << 43) >> 43) * 4096 + (((ldr >> 10) & 0xfffu) << 3);
}

uint32_t mov_w9(uint32_t value) { return 0x52800009u | value << 5; }

}  // namespace

bool find_map_store(const std::function<uint32_t(uint64_t)>& word, MapStore& out, const char*& why) {
    // The map's screen puts its icons together: each list with another picture.
    constexpr uint64_t kDraw = 0x80af08;
    out.lists = loaded_from(kDraw, word(kDraw), word(kDraw + 4));
    if (!out.lists) return why = "the first list", false;
    static const uint64_t use[][2] = {{0x80af10, 0x1c40}, {0x80af78, 0x3880}, {0x80afb0, 0x54c0}, {0x80afe8, 0x7100},
                                      {0x80b068, 0x8d40}, {0x80b020, 0xa980}, {0x80a444, 0xc5c0}};
    for (const auto& [at, offset] : use)
        if (word(at) != mov_w9(uint32_t(offset)) || loaded_from(at - 8, word(at - 8), word(at - 4)) != out.lists) return why = "a list", false;
    // The map's list of icons goes over the entries: their size, and which of the two worlds an entry is of.
    static const uint32_t walk[] = {0xf9400688, 0x9b1c2329, 0xb9402d29, 0x39400b6a, 0x3730006a, 0x35fffee9};
    if (word(0x80b990) != 0x5280061c) return why = "the size of an entry", false;
    for (int k = 0; k < 6; k++)
        if (word(0x80b9c0 + 4 * uint64_t(k)) != walk[k]) return why = "the walk over the entries", false;
    out.flags = loaded_from(0x80b980, word(0x80b980), word(0x80b984));
    if (!out.flags) return why = "the flags", false;
    // Which kinds are off: asked before each list with its number (mov w1).
    static const uint32_t off[] = {0x53057c28, 0x8b284928, 0x52912c89, 0x72a00069, 0xb8696908, 0x1ac12108, 0x531f7d00};
    static const uint64_t asks[kStoreLists] = {0x80af34, 0x80aefc, 0x80af64, 0x80af9c, 0x80afd4, 0x80b054, 0x80b00c, 0};
    for (int k = 0; k < 7; k++)
        if (word(0x61b4e0 + 4 * uint64_t(k)) != off[k]) return why = "the kinds that are off", false;
    for (int l = 0; l < kStoreLists; l++)
        if (asks[l] && word(asks[l]) != (0x52800001u | uint32_t(kOptionOf[l]) << 5)) return why = "a kind's number", false;
    out.options = loaded_from(0x61b4d8, word(0x61b4d8), word(0x61b4dc));
    return out.options ? true : (why = "the options", false);
}

uint32_t StoredMarker::kind() const {
    uint32_t k = uint32_t(list);
    for (int n = 7; n < 12; n++) {
        const uint32_t w = words[n];  // a small number says what it is, others which one
        k = k * 18 + (w < 16 ? w : w >> 31 ? 17 : 16);
    }
    return k;
}

uint64_t StoredMarker::id() const {
    uint64_t h = 0xcbf29ce484222325ull ^ uint64_t(list);
    for (uint32_t w : words) h = (h ^ w) * 0x100000001b3ull;
    return h;
}

bool read_map_store(uint64_t address, const uint8_t* data, bool other, uint32_t hidden, std::vector<StoredMarker>& out) {
    out.clear();
    for (int l = 0; l < kStoreLists; l++) {
        const uint8_t* list = data + kStoreOffsets[l];
        uint64_t head[4];  // functions, entries, how many, room for
        std::memcpy(head, list, sizeof head);
        if (head[1] != address + kStoreOffsets[l] + kHead || head[2] > kStoreEntries || head[3] != kStoreEntries) return false;
        if (kOptionOf[l] >= 0 && hidden << kOptionOf[l] >> 31) continue;
        for (uint64_t k = 0; k < head[2]; k++) {
            StoredMarker m;
            m.list = l;
            std::memcpy(m.words, list + kHead + k * kEntry, sizeof m.words);
            if (!m.words[8] || (m.words[11] != 0) != other) continue;  // the map's screen asks the same
            std::memcpy(&m.x, m.words, 12);
            if (!std::isfinite(m.x) || !std::isfinite(m.y) || !std::isfinite(m.z) || std::fabs(m.x) > 1e5f || std::fabs(m.z) > 1e5f) continue;
            out.push_back(m);
        }
    }
    return true;
}

}  // namespace nier::live
