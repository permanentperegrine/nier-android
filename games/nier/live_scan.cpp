#include "live_scan.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <tuple>

#if defined(__linux__)
#include <sys/uio.h>
#include <unistd.h>
#endif

namespace nier::live {

namespace {

constexpr size_t kPage = 4096, kBlock = 1 << 20;

bool copy_some(uint64_t address, uint8_t* out, size_t size, size_t& got) {
#if defined(__linux__)
    iovec to{out, size}, from{reinterpret_cast<void*>(address), size};
    const ssize_t n = process_vm_readv(getpid(), &to, 1, &from, 1, 0);
    got = n > 0 ? size_t(n) : 0;
    return got > 0;
#else
    (void)address, (void)out, (void)size;
    got = 0;
    return false;
#endif
}

bool all_zero(const uint8_t* p, size_t n) { return n == 0 || (p[0] == 0 && std::memcmp(p, p + 1, n - 1) == 0); }

template <class T>
T at(const uint8_t* p) {
    T v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

}  // namespace

bool read_memory(uint64_t address, void* out, size_t size) {
    uint8_t* p = static_cast<uint8_t*>(out);
    bool any = false;
    while (size) {
        size_t got = 0;
        if (copy_some(address, p, size, got)) {
            any = true;
        } else {  // an unmapped page: zeros, and on with the next one
            got = std::min<size_t>(size, kPage - address % kPage);
            std::memset(p, 0, got);
        }
        address += got, p += got, size -= got;
    }
    return any;
}

bool write_word(uint64_t address, uint32_t value) {
#if defined(__linux__)
    iovec from{&value, 4}, to{reinterpret_cast<void*>(address), 4};
    return process_vm_writev(getpid(), &from, 1, &to, 1, 0) == 4;
#else
    (void)address, (void)value;
    return false;
#endif
}

void each_block(Range r, size_t overlap, const std::function<bool(uint64_t, const uint8_t*, size_t)>& fn) {
    std::vector<uint8_t> buf(kBlock + overlap);
    for (uint64_t a = r.from; a < r.to; a += kBlock) {
        const size_t n = size_t(std::min<uint64_t>(kBlock + overlap, r.to - a));
        if (!read_memory(a, buf.data(), n) || all_zero(buf.data(), n)) continue;
        if (!fn(a, buf.data(), n)) return;
    }
}

// ---- items ----

bool slot_used(const Slot& s) { return s.status == kSlotUsed && s.id < 20000 && s.count >= 1 && s.count <= 9999; }
bool slot_empty(const Slot& s) { return s.id == kNone && (s.status == kNone || s.status == 0) && (s.count == 0 || s.count == kNone); }

std::vector<Slot> read_slots(uint64_t address, int count) {
    std::vector<Slot> s(count);
    if (!read_memory(address, s.data(), s.size() * sizeof(Slot))) s.clear();
    return s;
}

std::vector<ItemTable> find_item_tables(const std::vector<Range>& ranges) {
    std::vector<ItemTable> found;
    auto known = [&](uint64_t a) {
        for (const ItemTable& t : found)
            if (a >= t.address && a < t.address + uint64_t(t.run) * sizeof(Slot)) return true;
        return false;
    };
    for (const Range& r : ranges)
        each_block(r, 16, [&](uint64_t base, const uint8_t* p, size_t n) {
            for (size_t k = 4; k + 8 <= n; k += 4) {
                if (at<uint32_t>(p + k) != kSlotUsed) continue;
                if (!slot_used(at<Slot>(p + k - 4))) continue;
                const uint64_t here = base + k - 4;
                if (known(here)) continue;
                // The slots around it: twice the table (the items left in the player's last body follow it).
                const int around = 2 * kItemSlots;
                const uint64_t back = std::min<uint64_t>((here - r.from) / sizeof(Slot), around);
                const uint64_t ahead = std::min<uint64_t>((r.to - here) / sizeof(Slot), around);
                std::vector<Slot> s = read_slots(here - back * sizeof(Slot), int(back + ahead));
                if (s.empty()) continue;
                auto good = [&](size_t i) { return slot_used(s[i]) || slot_empty(s[i]); };
                size_t lo = size_t(back), hi = size_t(back);
                while (lo > 0 && good(lo - 1)) lo--;
                while (hi < s.size() && good(hi)) hi++;
                if (hi - lo < size_t(kItemSlots)) continue;
                ItemTable t{here - (back - lo) * sizeof(Slot), int(hi - lo), 0};
                std::vector<uint32_t> ids;
                for (size_t i = lo; i < lo + kItemSlots; i++)
                    if (slot_used(s[i])) ids.push_back(s[i].id);
                t.used = int(ids.size());
                std::sort(ids.begin(), ids.end());  // the game stacks an item in one slot
                const size_t distinct = size_t(std::unique(ids.begin(), ids.end()) - ids.begin());
                if (distinct * 10 < ids.size() * 9) continue;
                found.push_back(t);
            }
            return found.size() < 64;
        });
    return found;
}

int players_table(const std::vector<TableState>& tables) {
    int best = -1;
    auto rank = [&](const TableState& t) {
        const auto same = std::count_if(tables.begin(), tables.end(), [&](const TableState& o) { return o.money == t.money; });
        return std::tuple(t.changes, t.global, same == 1, t.used);
    };
    for (size_t k = 0; k < tables.size(); k++)
        if (best < 0 || rank(tables[k]) > rank(tables[size_t(best)])) best = int(k);
    return best;
}

std::map<uint32_t, std::string> find_item_names(const std::vector<Range>& ranges, std::string& how) {
    // Three items whose ids are known and follow each other; the records of a table are a fixed distance apart.
    static const char* const names[3] = {"item_mt_machine_S", "item_mt_machine_M", "item_mt_machine_L"};
    constexpr uint32_t kFirst = 580;
    std::vector<uint64_t> spots[3], pointers[3];
    for (const Range& r : ranges)
        each_block(r, 32, [&](uint64_t base, const uint8_t* p, size_t n) {
            for (const uint8_t *q = p, *end = p + std::min(n, kBlock); q < end;) {
                q = static_cast<const uint8_t*>(std::memchr(q, 'i', size_t(end - q)));
                if (!q) break;
                if (size_t(p + n - q) >= 18 && std::memcmp(q, names[0], 16) == 0 && q[17] == 0)
                    for (int k = 0; k < 3; k++)
                        if (q[16] == uint8_t(names[k][16]) && spots[k].size() < 256) spots[k].push_back(base + (q - p));
                q++;
            }
            return true;
        });
    how = "names seen " + std::to_string(spots[0].size()) + "/" + std::to_string(spots[1].size()) + "/" +
          std::to_string(spots[2].size());
    std::map<uint32_t, std::string> out;
    if (spots[0].empty() || spots[1].empty() || spots[2].empty()) return out;

    auto text = [](uint64_t a) {
        char s[64] = {};
        read_memory(a, s, sizeof s - 1);
        size_t n = 0;
        while (n < 63 && (std::isalnum(uint8_t(s[n])) || s[n] == '_')) n++;
        return n >= 3 && s[n] == 0 ? std::string(s, n) : std::string();
    };
    auto u32 = [](uint64_t a) { uint32_t v = 0; read_memory(a, &v, 4); return v; };
    auto u64 = [](uint64_t a) { uint64_t v = 0; read_memory(a, &v, 8); return v; };
    auto from = [&](const std::vector<uint64_t> (&where)[3], bool pointer) {
        for (uint64_t a : where[0])
            for (uint64_t b : where[1]) {
                const int64_t stride = int64_t(b - a);
                if (stride < 8 || stride > 4096 || stride % 4) continue;
                if (std::find(where[2].begin(), where[2].end(), b + stride) == where[2].end()) continue;
                for (int64_t d = -stride; d <= stride; d += 4) {
                    if (u32(a + d) != kFirst || u32(b + d) != kFirst + 1 || u32(b + stride + d) != kFirst + 2) continue;
                    for (int dir = -1; dir <= 1; dir += 2) {
                        int bad = 0;
                        for (int64_t k = dir < 0 ? -1 : 0; std::llabs(k) < 4000 && bad < 8; k += dir) {
                            const uint64_t rec = a + k * stride;
                            const uint32_t id = u32(rec + d);
                            const std::string s = id < 20000 ? text(pointer ? u64(rec) : rec) : std::string();
                            if (s.empty()) bad++;
                            else bad = 0, out.emplace(id, s);
                        }
                    }
                    how += std::string(pointer ? ", table of pointers" : ", table of names") + " at " +
                           std::to_string(a) + " stride " + std::to_string(stride) + " id at " + std::to_string(d);
                    return true;
                }
            }
        return false;
    };
    if (from(spots, false)) return out;
    uint64_t lowest = ~0ull;  // the ranges come in any order: the heap can be below the module
    for (const Range& r : ranges) lowest = std::min(lowest, r.from);
    for (const Range& r : ranges)
        each_block(r, 0, [&](uint64_t base, const uint8_t* p, size_t n) {
            for (size_t k = 0; k + 8 <= n; k += 8) {
                const uint64_t v = at<uint64_t>(p + k);
                if (v < lowest) continue;
                for (int j = 0; j < 3; j++)
                    if (pointers[j].size() < 256 && std::find(spots[j].begin(), spots[j].end(), v) != spots[j].end())
                        pointers[j].push_back(base + k);
            }
            return true;
        });
    how += ", pointers " + std::to_string(pointers[0].size()) + "/" + std::to_string(pointers[1].size()) + "/" +
           std::to_string(pointers[2].size());
    from(pointers, true);
    return out;
}

// ---- classes ----

Classes find_classes(const Module& m) {
    Classes c;
    c.data = m.data;
    c.is_vtable.assign(size_t(m.data.size() / 8 + 1), false);
    std::vector<uint8_t> ro(m.ro.size());
    if (!ro.empty()) read_memory(m.ro.from, ro.data(), ro.size());
    auto class_name = [&](uint64_t a) {  // an Itanium type name: "N6app5cItemE", "6Pl0000"
        std::string s;
        if (!m.ro.has(a)) return s;
        const size_t o = size_t(a - m.ro.from);
        size_t n = 0;
        while (o + n < ro.size() && n < 200 && (std::isalnum(ro[o + n]) || ro[o + n] == '_')) n++;
        if (n < 3 || o + n >= ro.size() || ro[o + n]) return s;
        if (ro[o] != 'N' && ro[o] != 'S' && !std::isdigit(ro[o])) return s;
        s.assign(reinterpret_cast<const char*>(&ro[o]), n);
        return s;
    };
    std::vector<uint8_t> d(m.data.size());
    if (d.empty()) return c;
    read_memory(m.data.from, d.data(), d.size());
    const size_t words = d.size() / 8;
    auto w = [&](size_t k) { return at<uint64_t>(&d[k * 8]); };
    std::unordered_map<uint64_t, std::string> types;
    for (size_t k = 0; k + 1 < words; k++)
        if (m.all.has(w(k)) && !m.text.has(w(k)) && m.ro.has(w(k + 1)))
            if (std::string s = class_name(w(k + 1)); !s.empty()) types.emplace(m.data.from + k * 8, std::move(s));
    for (size_t k = 1; k + 1 < words; k++) {
        if (!m.text.has(w(k + 1)) || (w(k + 1) & 3)) continue;
        const int64_t top = int64_t(w(k - 1));
        if (top > 0 || top < -0x100000) continue;
        const uint64_t type = w(k);
        auto t = types.find(type);
        if (t == types.end() && (type || top)) continue;  // no type information: two zero words
        const uint64_t v = m.data.from + (k + 1) * 8;
        c.is_vtable[k + 1] = true;
        c.name.emplace(v, t == types.end() ? std::string() : t->second + (top ? " (base at " + std::to_string(-top) + ")" : ""));
    }
    return c;
}

std::map<uint64_t, Instances> count_instances(const Classes& c, const std::vector<Range>& ranges) {
    std::map<uint64_t, Instances> out;
    for (const Range& r : ranges)
        each_block(r, 0, [&](uint64_t base, const uint8_t* p, size_t n) {
            for (size_t k = 0; k + 8 <= n; k += 8) {
                const uint64_t v = at<uint64_t>(p + k);
                if (!c.has(v)) continue;
                Instances& i = out[v];
                if (i.count < 4) i.first[i.count] = base + k;
                i.count++;
            }
            return true;
        });
    return out;
}

// ---- strings ----

std::map<std::string, uint64_t> find_strings(const std::vector<Range>& ranges, const std::vector<std::string>& words,
                                             size_t limit) {
    static const std::vector<bool> plain = [] {
        std::vector<bool> t(256);
        for (int k = 0; k < 256; k++) t[k] = (k < 128 && std::isalnum(k)) || k == '_' || k == '-' || k == '.' || k == '/';
        return t;
    }();
    std::map<std::string, uint64_t> out;
    auto take = [&](const std::string& s, uint64_t a) {
        std::string low = s;
        for (char& ch : low) ch = char(std::tolower(uint8_t(ch)));
        for (const std::string& word : words)
            if (low.find(word) != std::string::npos) {
                out.emplace(s, a);
                return;
            }
    };
    for (const Range& r : ranges)
        each_block(r, 128, [&](uint64_t base, const uint8_t* p, size_t n) {
            const size_t end = std::min(n, kBlock);
            // `step` 1: ASCII, 2: UTF-16. A string starts after something that is not a character of one.
            for (size_t step = 1; step <= 2; step++) {
                auto ok = [&](size_t k) { return k + step <= n && plain[p[k]] && (step == 1 || p[k + 1] == 0); };
                for (size_t k = 0; k < end;) {
                    if (!ok(k)) {
                        k += step;
                        continue;
                    }
                    size_t e = k;
                    while (e - k < 64 * step && ok(e)) e += step;
                    const size_t len = (e - k) / step;
                    const bool ends = e + step <= n && p[e] == 0 && (step == 1 || p[e + 1] == 0);
                    if (len >= 5 && len < 64 && ends) {
                        std::string s;
                        for (size_t q = k; q < e; q += step) s += char(p[q]);
                        take(s, base + k);
                    }
                    k = e + step;
                }
            }
            return out.size() < limit;
        });
    return out;
}

std::vector<TextTable> find_text_tables(const std::vector<Range>& ranges, size_t row_limit) {
    constexpr uint32_t kMaxKey = 64, kMaxText = 2000;
    constexpr size_t kMost = 8 + 2 * (kMaxKey + kMaxText);  // a record's largest size
    // One record at p, `left` bytes there: its size, 0 when it is none.
    auto record = [](const uint8_t* p, size_t left, std::string* key, std::string* text) -> size_t {
        if (left < 16) return 0;
        const uint32_t n = at<uint32_t>(p);
        if (n < 3 || n > kMaxKey || left < 8 + size_t(n) * 2) return 0;
        uint32_t letters = 0;
        for (; letters < n; letters++) {
            const uint16_t ch = at<uint16_t>(p + 4 + 2 * letters);
            if (ch >= 128 || (!std::isalnum(ch) && ch != '_')) break;
        }
        if (letters < 2) return 0;
        for (uint32_t k = letters; k < n; k++)  // only zeros may follow the key
            if (at<uint16_t>(p + 4 + 2 * k)) return 0;
        const uint8_t* q = p + 4 + 2 * size_t(n);
        const uint32_t m = at<uint32_t>(q);
        if (!m || m > kMaxText || left < 8 + 2 * (size_t(n) + m)) return 0;
        bool ended = false;
        for (uint32_t k = 0; k < m; k++) {
            const uint16_t ch = at<uint16_t>(q + 4 + 2 * k);
            if (!ch) ended = true;
            else if (ended || (ch < 32 && ch != '\n' && ch != '\r' && ch != '\t')) return 0;
            else if (text) {
                if (ch < 0x80) *text += char(ch < 32 ? ' ' : ch);
                else if (ch < 0x800) *text += char(0xC0 | ch >> 6), *text += char(0x80 | (ch & 63));
                else if (ch >= 0xD800 && ch < 0xE000) *text += '?';
                else *text += char(0xE0 | ch >> 12), *text += char(0x80 | (ch >> 6 & 63)), *text += char(0x80 | (ch & 63));
            }
        }
        if (key)
            for (uint32_t k = 0; k < letters; k++) *key += char(p[4 + 2 * k]);
        return 8 + 2 * (size_t(n) + m);
    };
    std::vector<TextTable> out;
    size_t rows = 0;
    std::vector<uint8_t> more(kBlock);
    for (const Range& r : ranges) {
        uint64_t past = r.from;  // the end of the last table
        each_block(r, 4 * kMost, [&](uint64_t base, const uint8_t* p, size_t n) {
            const size_t end = std::min(n, kBlock);
            for (size_t k = 0; k < end; k += 2) {
                if (k + 16 > n) break;
                if (p[k] < 3 || p[k] > kMaxKey || p[k + 1] || p[k + 2] || p[k + 3] || p[k + 5]) continue;
                if (base + k < past) continue;
                size_t e = k;
                int good = 0;
                for (; good < 4; good++) {
                    const size_t size = record(p + e, n - e, nullptr, nullptr);
                    if (!size) break;
                    e += size;
                }
                if (good < 4) continue;
                TextTable t{base + k, {}};
                for (uint64_t a = t.address; rows < row_limit;) {
                    const size_t have = size_t(std::min<uint64_t>(more.size(), r.to - a));
                    read_memory(a, more.data(), have);
                    size_t used = 0;
                    while (rows < row_limit) {
                        std::string key, text;
                        const size_t size = record(&more[used], have - used, &key, &text);
                        if (!size) break;
                        t.rows.emplace_back(std::move(key), std::move(text));
                        used += size, rows++;
                    }
                    a += used, past = a;
                    if (!used || have - used >= kMost) break;  // not just the end of what was read
                }
                out.push_back(std::move(t));
                if (rows >= row_limit) return false;
            }
            return true;
        });
        if (rows >= row_limit) break;
    }
    return out;
}

std::map<uint32_t, std::string> item_titles(const std::vector<TextTable>& tables) {
    static const std::string kKey = "CORE_ITEM_NAME_";
    std::map<uint32_t, std::string> out;
    for (const bool american : {false, true})
        for (const TextTable& t : tables)
            for (const auto& [key, text] : t.rows) {
                if (key.compare(0, kKey.size(), kKey) != 0 || text.empty()) continue;
                size_t k = kKey.size();
                uint32_t id = 0;
                for (; k < key.size() && k < kKey.size() + 6 && std::isdigit(uint8_t(key[k])); k++) id = id * 10 + uint32_t(key[k] - '0');
                if (k == kKey.size() || key.substr(k) != (american ? "_US" : "")) continue;
                out[id] = text;
            }
    return out;
}

std::vector<uint32_t> quest_numbers(const std::vector<TextTable>& tables) {
    static const std::string kKey = "PAUSE_QUEST_NAME_q";
    std::vector<uint32_t> out;
    for (const TextTable& t : tables)
        for (const auto& row : t.rows) {
            const std::string& key = row.first;
            if (key.size() < kKey.size() + 3 || key.compare(0, kKey.size(), kKey) != 0) continue;
            uint32_t id = 0;
            bool good = true;
            for (size_t k = kKey.size(); k < kKey.size() + 3; k++) good &= std::isdigit(uint8_t(key[k])) != 0, id = id * 10 + uint32_t(key[k] - '0');
            if (good) out.push_back(id);
        }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::vector<IdList> find_id_lists(const std::vector<Range>& ranges, const std::vector<uint32_t>& ids, size_t limit) {
    constexpr uint32_t kMaxStride = 256, kLeast = 8, kSpan = 0x1000;
    std::vector<uint8_t> known(kSpan);  // 1: a decimal number, 2: a hexadecimal one
    for (uint32_t id : ids) {
        if (id >= 1000) continue;
        known[id] |= 1;
        known[(id / 100) << 8 | (id / 10 % 10) << 4 | id % 10] |= 2;
    }
    std::vector<IdList> out;
    for (const Range& r : ranges) {
        uint64_t past = r.from;
        each_block(r, 1024 * kMaxStride, [&](uint64_t base, const uint8_t* p, size_t n) {
            const size_t end = std::min(n, kBlock);
            for (size_t k = 0; k < end && k + 4 <= n; k += 4) {
                const uint32_t first = at<uint32_t>(p + k);
                if (first >= kSpan || !known[first] || base + k < past) continue;
                IdList best;
                for (uint32_t stride = 4; stride <= kMaxStride; stride += 4)
                    for (const uint8_t kind : {1, 2}) {
                        if (!(known[first] & kind)) continue;
                        uint32_t seen[1024], count = 0;
                        for (size_t a = k; a + 4 <= n && count < 1024; a += stride) {
                            const uint32_t v = at<uint32_t>(p + a);
                            if (v >= kSpan || !(known[v] & kind) || std::find(seen, seen + count, v) != seen + count) break;
                            seen[count++] = v;
                        }
                        if (count >= kLeast && count > best.count) best = {base + k, stride, count, kind == 2};
                    }
                if (!best.count) continue;
                out.push_back(best);
                past = best.address + uint64_t(best.stride) * (best.count - 1) + 4;
                if (out.size() >= limit) return false;
            }
            return true;
        });
        if (out.size() >= limit) break;
    }
    return out;
}

std::vector<PhraseHit> find_phrases(const std::vector<Range>& ranges, const std::vector<std::string>& phrases, size_t each) {
    std::vector<PhraseHit> out;
    std::vector<size_t> seen(phrases.size() * 2);
    std::vector<size_t> by_first[256];
    size_t longest = 0;
    for (size_t k = 0; k < phrases.size(); k++) {
        if (phrases[k].size() < 2) continue;
        by_first[uint8_t(phrases[k][0])].push_back(k), longest = std::max(longest, phrases[k].size());
    }
    for (const Range& r : ranges)
        each_block(r, 2 * longest, [&](uint64_t base, const uint8_t* p, size_t n) {
            const size_t end = std::min(n, kBlock);
            for (size_t k = 0; k + 4 <= n && k < end; k++) {
                if (by_first[p[k]].empty()) continue;
                const size_t step = p[k + 1] ? 1 : 2;
                for (size_t i : by_first[p[k]]) {
                    const std::string& s = phrases[i];
                    if (p[k + step] != uint8_t(s[1]) || k + s.size() * step > n || seen[2 * i + step - 1] >= each) continue;
                    size_t j = 0;
                    while (j < s.size() && p[k + j * step] == uint8_t(s[j]) && (step == 1 || !p[k + j * step + 1])) j++;
                    if (j < s.size()) continue;
                    seen[2 * i + step - 1]++;
                    out.push_back({i, step == 2, base + k});
                }
            }
            return true;
        });
    return out;
}

// ---- switches ----

namespace {
constexpr uint32_t kOn[4] = {1, 0x3f800000, 0x42c80000, 0x437f0000};  // 1, 1.0, 100.0, 255.0
}

void Switches::gather(const std::vector<Range>& ranges, size_t limit) {
    found_.clear();
    for (const Range& r : ranges)
        each_block(r, 0, [&](uint64_t base, const uint8_t* p, size_t n) {
            for (size_t k = 0; k + 4 <= n; k += 4) {
                const uint32_t v = at<uint32_t>(p + k);
                if (v != kOn[0] && v != kOn[1] && v != kOn[2] && v != kOn[3]) continue;
                const uint32_t kind = v == kOn[0] ? 0 : v == kOn[1] ? 1 : v == kOn[2] ? 2 : 3;
                found_.push_back((base + k) | kind);
            }
            return found_.size() < limit;
        });
}

void Switches::keep(bool on) {
    std::vector<uint8_t> buf(kBlock);
    uint64_t from = 0, to = 0;  // what buf holds
    size_t kept = 0;
    for (size_t k = 0; k < found_.size(); k++) {
        const uint64_t f = found_[k], a = f & ~3ull;
        if (a < from || a + 4 > to) {  // the page, or as much as the next words need
            uint64_t last = a;
            for (size_t j = k; j < found_.size() && (found_[j] & ~3ull) >= a && (found_[j] & ~3ull) + 4 <= a + kBlock &&
                               (found_[j] & ~3ull) - last < kPage; j++)
                last = found_[j] & ~3ull;
            from = a, to = last + 4;
            read_memory(from, buf.data(), size_t(to - from));
        }
        if (at<uint32_t>(&buf[a - from]) == (on ? kOn[f & 3] : 0)) found_[kept++] = f;
    }
    found_.resize(kept);
}

std::vector<Switches::Word> Switches::words() const {
    std::vector<Word> w;
    for (uint64_t f : found_) w.push_back({f & ~3ull, kOn[f & 3]});
    return w;
}

std::vector<Switches::Word> narrow(std::vector<Switches::Word> all,
                                   const std::function<bool(const std::vector<Switches::Word>&)>& works) {
    if (all.empty() || !works(all)) return {};
    while (all.size() > 1) {
        const auto mid = all.begin() + all.size() / 2;
        std::vector<Switches::Word> first(all.begin(), mid), second(mid, all.end());
        if (works(first)) all = std::move(first);
        else if (works(second)) all = std::move(second);
        else break;  // it takes some of both
    }
    return all;
}

// ---- the player ----

namespace {
float distance(const Walk::Point& a, const float* f) { return std::hypot(a.x - f[0], a.y - f[1], a.z - f[2]); }
constexpr float kStill = 0.02f;
constexpr size_t kMaxPoints = 8u << 20;  // 24 bytes each
}  // namespace

void Walk::begin(const std::vector<Range>& ranges) {
    points_.clear();
    for (const Range& r : ranges)
        each_block(r, 0, [&](uint64_t base, const uint8_t* p, size_t n) {
            for (size_t k = 0; k + 16 <= n; k += 16) {
                if (at<uint32_t>(p + k + 12) != 0x3F800000u) continue;
                float f[3];
                std::memcpy(f, p + k, 12);
                bool good = true;
                for (float v : f) good &= std::isfinite(v) && std::fabs(v) < 20000.0f;
                if (!good || std::fabs(f[0]) + std::fabs(f[2]) < 1.5f) continue;  // units, colours, the origin
                points_.push_back({base + k, f[0], f[1], f[2]});
            }
            return points_.size() < kMaxPoints;
        });
}

void Walk::refresh(const std::function<bool(Point&, const float*)>& keep) {
    std::vector<uint8_t> buf(kBlock);
    uint64_t have = ~0ull;
    size_t out = 0;
    for (size_t k = 0; k < points_.size(); k++) {
        Point p = points_[k];
        const uint64_t block = p.address & ~uint64_t(kBlock - 1);
        float f[4] = {};
        // Many points in a block: the whole block at once; when few are left, each by itself.
        if (points_.size() > 20000) {
            if (block != have) read_memory(block, buf.data(), buf.size()), have = block;
            std::memcpy(f, &buf[size_t(p.address - block)], 16);
        } else {
            read_memory(p.address, f, 16);
        }
        if (f[3] == 1.0f && std::isfinite(f[0]) && std::isfinite(f[1]) && std::isfinite(f[2]) && keep(p, f))
            points_[out++] = p;
    }
    points_.resize(out);
}

void Walk::still() {
    refresh([](Point& p, const float* f) { return distance(p, f) < kStill; });
}
void Walk::mark() {
    refresh([](Point& p, const float* f) { return p.x = f[0], p.y = f[1], p.z = f[2], true; });
}
void Walk::moved(float least, float most) {
    refresh([=](Point& p, const float* f) {
        const float d = distance(p, f);
        return d >= least && d <= most;
    });
}

std::vector<std::vector<Walk::Point>> clusters(const std::vector<Walk::Point>& points, float radius) {
    std::vector<std::vector<Walk::Point>> out;
    for (const Walk::Point& p : points) {
        const float f[3] = {p.x, p.y, p.z};
        auto it = std::find_if(out.begin(), out.end(), [&](const auto& c) { return distance(c.front(), f) < radius; });
        if (it != out.end()) it->push_back(p);
        else if (out.size() < 4096) out.push_back({p});
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.size() > b.size(); });
    return out;
}

}  // namespace nier::live
