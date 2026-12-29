#include "pair_scan.h"

#include <algorithm>
#include <cstdio>
#include <set>

namespace nier::pair {

namespace {

constexpr uint64_t kWhole = 24 << 10, kAround = 0x800;  // a larger function: only what is around the place

std::string hex(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "%llx", (unsigned long long)v);
    return b;
}

}  // namespace

std::vector<Piece> find_code(const nx::GuestCode& code, uint64_t base, const uint32_t* text, size_t words,
                             const std::vector<std::pair<const uint64_t*, size_t>>& pointers, const Wanted& wanted, uint64_t most) {
    std::vector<Piece> found;
    const auto add = [&](uint64_t at, int rank, const std::string& why) {
        const uint64_t from = code.start(at), to = code.end(at);
        if (!from) return;
        if (to - from <= kWhole) {
            found.push_back({from, to, rank, why});
        } else {
            const uint64_t here = at & ~uint64_t(3);
            found.push_back({here - std::min(here - from, kAround), std::min(to, here + kAround), rank, why});
        }
    };
    const auto callees = [&](uint64_t at, int rank, const std::string& why) {
        const uint64_t from = code.start(at);
        if (!from) return;
        for (uint64_t c : code.callees(from, std::min(code.end(at), from + kWhole))) add(c, rank, why);
    };
    const auto is = [](const std::vector<uint64_t>& list, uint64_t v) { return std::find(list.begin(), list.end(), v) != list.end(); };

    for (uint64_t f : wanted.functions) add(f, 0, "wanted"), callees(f, 1, "called by " + hex(f - base));

    // One pass over the code: calls, addresses and large offsets made of two instructions, writes of the flags.
    std::map<uint64_t, std::vector<uint64_t>> calls;  // function -> where it is called
    struct Half {
        uint64_t value = 0;
        size_t at = 0;
    };
    Half page[32], low[32];
    constexpr size_t kFar = 64;  // instructions between the two
    std::vector<uint64_t> near_names;
    for (size_t k = 0; k < words; k++) {
        const uint32_t w = text[k];
        const uint64_t at = base + 4 * k;
        const uint32_t d = w & 31, n = w >> 5 & 31;
        if ((w & 0xfc000000u) == 0x94000000u) {
            calls[at + uint64_t(int64_t(int32_t(w << 6)) >> 4)].push_back(at);
        } else if ((w & 0x9f000000u) == 0x90000000u) {
            const int64_t imm = int64_t(int32_t(((w >> 5 & 0x7ffff) << 2 | (w >> 29 & 3)) << 11)) >> 11;
            page[d] = {(at & ~4095ull) + uint64_t(imm * 4096), k + 1};
        } else if ((w & 0xffc00000u) == 0x91000000u || (w & 0xffc00000u) == 0xf9400000u) {
            if (!page[n].at || k + 1 - page[n].at > kFar) continue;
            const uint64_t a = page[n].value + (w >> 10 & 4095) * (w >> 24 == 0xf9 ? 8 : 1);
            if (is(wanted.names, a)) add(at, 1, "names " + hex(a - base)), near_names.push_back(at);
            if (is(wanted.globals, a)) add(at, 2, "global " + hex(a - base));
        } else if ((w & 0xffe00000u) == 0x52800000u) {
            low[d] = {w >> 5 & 0xffff, k + 1};
        } else if ((w & 0xffe00000u) == 0x72a00000u && low[d].at && k + 1 - low[d].at <= 8) {
            const uint64_t v = uint64_t(w >> 5 & 0xffff) << 16 | low[d].value;
            for (const auto& [from, to] : wanted.fields)
                if (v >= from && v < to) add(at, 2, "field +" + hex(v));
        } else if (wanted.flags && (w & 0xffc00000u) == 0xb9000000u && (w >> 10 & 4095) * 4 == wanted.flags) {
            add(at, 2, "writes +" + hex(wanted.flags));
        }
    }

    for (uint64_t f : wanted.callers_of) {
        const auto direct = calls.find(f);
        if (direct == calls.end()) continue;
        for (uint64_t at : direct->second) {
            add(at, 1, "calls " + hex(f - base)), callees(at, 3, "called by a caller of " + hex(f - base));
            const auto above = calls.find(code.start(at));
            if (above != calls.end() && above->second.size() <= 24)
                for (uint64_t up : above->second) add(up, 2, "calls a caller of " + hex(f - base));
        }
    }
    // Where a name is given to a function: in the code next to it, or beside it in a table.
    for (uint64_t at : near_names)
        for (uint64_t a : code.addresses(at - std::min<uint64_t>(at - base, 0x40), at + 0x40))
            if (code.has(a) && code.start(a) == a) add(a, 1, "bound near " + hex(at - base)), callees(a, 2, "called by one bound near " + hex(at - base));
    for (const auto& [p, n] : pointers)
        for (size_t k = 0; k < n; k++) {
            if (is(wanted.names, p[k])) {
                for (size_t j = k - std::min<size_t>(k, 3); j < std::min(n, k + 4); j++)
                    if (code.has(p[j])) add(p[j], 1, "beside the name " + hex(p[k] - base)), callees(p[j], 2, "called by one beside the name " + hex(p[k] - base));
            } else if (is(wanted.callers_of, p[k])) {
                for (size_t j = k - std::min<size_t>(k, 3); j < std::min(n, k + 4); j++)
                    if (code.has(p[j])) add(p[j], 2, "in a table with " + hex(p[k] - base));
            }
        }

    std::stable_sort(found.begin(), found.end(), [](const Piece& a, const Piece& b) { return a.rank < b.rank; });
    std::vector<Piece> out;
    std::set<std::pair<uint64_t, uint64_t>> seen;
    uint64_t total = 0;
    for (Piece& p : found) {
        if (!seen.insert({p.from, p.to}).second || total + (p.to - p.from) > most) continue;
        total += p.to - p.from;
        out.push_back(std::move(p));
    }
    return out;
}

std::string base64(const uint8_t* p, size_t n) {
    static const char* const digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string s;
    s.reserve((n + 2) / 3 * 4);
    for (size_t k = 0; k < n; k += 3) {
        const uint32_t v = uint32_t(p[k]) << 16 | (k + 1 < n ? uint32_t(p[k + 1]) << 8 : 0) | (k + 2 < n ? p[k + 2] : 0);
        s += digits[v >> 18], s += digits[v >> 12 & 63];
        s += k + 1 < n ? digits[v >> 6 & 63] : '=', s += k + 2 < n ? digits[v & 63] : '=';
    }
    return s;
}

}  // namespace nier::pair
