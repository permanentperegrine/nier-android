#include "live_scan.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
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
bool slot_held(const Slot& s) { return s.id < 20000 && s.count >= 1 && s.count <= 9999; }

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

ItemKind item_kind(uint32_t id) {
    if (id >= 81 && id <= 86) return kKeyItem;  // outfits, added later in a gap
    if (id < 100) return kRestore;
    if (id < 160 || (id >= 170 && id < 300)) return kEnhance;
    if (id < 500) return kSupport;  // speed salves, bait, luck, E-Drug
    if (id < 700) return kMaterial;
    if (id < 1000) return kKeyItem;
    return id >= kFirstFish && id < kFirstFish + 1000 ? kFish : kOtherItem;
}

int players_table(const std::vector<TableState>& tables) {
    int best = -1;
    if (std::count_if(tables.begin(), tables.end(), [](const TableState& t) { return t.global; }) >= 2)
        for (size_t k = tables.size(); k-- > 0;)
            if (tables[k].global) return int(k);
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

std::vector<WordWatch::Change> WordWatch::look(const std::vector<uint32_t>& now) {
    std::vector<Change> out;
    if (now.size() != last_.size()) {
        last_ = now, times_.assign(now.size(), 0);
        return out;
    }
    for (size_t k = 0; k < now.size(); k++)
        if (now[k] != last_[k] && times_[k] < kNoisy) out.push_back({uint32_t(k), last_[k], now[k]});
    last_ = now;
    if (out.size() > kLoad) out.clear();
    for (const Change& c : out) times_[c.index]++;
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
            if (ch >= 128 || (!std::isalnum(ch) && ch != '_' && ch != '/')) break;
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
    auto out = numbered_texts(tables, "CORE_ITEM_NAME_");
    for (auto& [n, text] : numbered_texts(tables, "CORE_FISH_"))
        if (n < kFishes) out[kFirstFish + n] = std::move(text);
    return out;
}

std::map<uint32_t, std::string> weapon_titles(const std::vector<TextTable>& tables) {
    auto out = numbered_texts(tables, "CORE_WP_NAME_");
    for (const TextTable& t : tables)
        for (const auto& [key, text] : t.rows) {
            if (text.empty()) continue;
            if (key == "CORE_WP_NAME_00f0") out[1875] = text;
            if (key == "CORE_WP_NAME_00f1") out[1876] = text;
        }
    return out;
}

std::map<uint32_t, std::string> numbered_texts(const std::vector<TextTable>& tables, const std::string& prefix) {
    std::map<uint32_t, std::string> out;
    for (const bool american : {false, true})
        for (const TextTable& t : tables)
            for (const auto& [key, text] : t.rows) {
                if (key.compare(0, prefix.size(), prefix) != 0 || text.empty()) continue;
                size_t k = prefix.size();
                uint32_t id = 0;
                for (; k < key.size() && k < prefix.size() + 6 && std::isdigit(uint8_t(key[k])); k++) id = id * 10 + uint32_t(key[k] - '0');
                if (k == prefix.size() || key.substr(k) != (american ? "_US" : "")) continue;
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

std::vector<Quest> find_quests(Range read_only) {
    constexpr size_t kRecord = 0x34, kCount = 68;
    static const uint8_t first[10] = {20, 0, 0, 0, 'q', '0', '2', '0', 0, 's'};
    std::vector<Quest> out;
    each_block(read_only, kRecord * kCount, [&](uint64_t, const uint8_t* p, size_t n) {
        for (size_t k = 0; k + kRecord * kCount <= n && out.empty(); k += 4) {
            if (std::memcmp(p + k, first, sizeof first)) continue;
            for (uint32_t i = 0; i < kCount; i++) {
                const uint8_t* q = p + k + i * kRecord;
                const uint32_t number = at<uint32_t>(q);
                char name[8];
                std::snprintf(name, sizeof name, "q%03u", number % 1000);
                if (at<uint32_t>(q + 0x30) == 0 && std::memcmp(q + 4, name, 5) == 0) out.push_back({number, i});
            }
            // Two whose places are known from what appeared in a save when they were accepted.
            auto has = [&](uint32_t number, uint32_t place) {
                return std::any_of(out.begin(), out.end(), [&](const Quest& q) { return q.number == number && q.place == place; });
            };
            if (!has(120, 16) || !has(770, 61)) out.clear();
        }
        return out.empty();
    });
    return out;
}

QuestState quest_state(uint32_t value) {
    if (value == 1) return {QuestState::kRunning, QuestState::kToReport};
    if (value >= 100 && value < 200) return {QuestState::kRunning, value - 100};
    if (value >= 200 && value < 300) return {QuestState::kFailed, value - 200};
    if (value >= 2 && value <= 4) return {QuestState::kDone, value};
    return {};
}

std::map<std::string, std::string> quest_texts(const std::vector<TextTable>& tables) {
    static const std::string kKey = "PAUSE_QUEST_";
    std::map<std::string, std::string> out;
    for (const bool american : {false, true})
        for (const TextTable& t : tables)
            for (const auto& [key, text] : t.rows) {
                if (key.compare(0, kKey.size(), kKey) != 0 || text.empty()) continue;
                const bool us = key.size() > 3 && key.compare(key.size() - 3, 3, "_US") == 0;
                if (us == american) out[us ? key.substr(0, key.size() - 3) : key] = text;
            }
    return out;
}

namespace {
std::string quest_text(const std::map<std::string, std::string>& texts, const char* format, uint32_t number, uint32_t step = 0) {
    char key[64];
    std::snprintf(key, sizeof key, format, number, step);
    const auto i = texts.find(key);
    return i == texts.end() ? "" : i->second;
}
}  // namespace

std::string quest_name(const std::map<std::string, std::string>& texts, uint32_t number) {
    const std::string s = quest_text(texts, "PAUSE_QUEST_NAME_q%03u", number);
    return s.empty() ? quest_text(texts, "PAUSE_QUEST_NAME_Q%03u", number) : s;
}

std::string quest_help(const std::map<std::string, std::string>& texts, uint32_t number, QuestState state) {
    std::string s;
    if (state.kind == QuestState::kRunning && state.step == QuestState::kToReport)
        s = quest_text(texts, "PAUSE_QUEST_HELP_Q%03u/CLR", number);
    if (state.kind == QuestState::kRunning)  // some steps have no text of their own: the last one that has
        for (uint32_t k = state.step; k > 0 && s.empty(); k--) s = quest_text(texts, "PAUSE_QUEST_HELP_Q%03u/RUN_%u", number, k);
    if (state.kind == QuestState::kFailed) s = quest_text(texts, "PAUSE_QUEST_HELP_Q%03u/FAIL_%u", number, state.step);
    if (state.kind == QuestState::kDone) {
        if (state.step == 4) s = quest_text(texts, "PAUSE_QUEST_HELP_Q%03u/FIN", number);
        if (s.empty()) s = quest_text(texts, "PAUSE_QUEST_HELP_Q%03u/DONE", number);
    }
    return s;
}

std::vector<QuestNeed> quest_needs(uint64_t address) {
    constexpr uint32_t kRecord = 0x18, kMost = 4096, kFirstNoItem = 1000;  // weapons and the like come after the items
    uint8_t head[0x14];
    if (!address || !read_memory(address, head, sizeof head)) return {};
    const uint32_t from = at<uint32_t>(head + 8), count = at<uint32_t>(head + 0x10);
    if (from < sizeof head || from > 0x10000 || !count || count > kMost) return {};
    std::vector<uint8_t> all(size_t(count) * kRecord);
    if (!read_memory(address + from, all.data(), all.size())) return {};
    std::vector<QuestNeed> out;
    for (uint32_t k = 0; k < count; k++) {
        const uint8_t* r = &all[size_t(k) * kRecord];
        const QuestNeed n{at<uint16_t>(r), r[2], r[8], at<uint32_t>(r + 0xc), at<uint32_t>(r + 0x10), r[0x14]};
        if (n.quest >= 1000) return {};
        if (n.place >= 1 && n.place <= 5 && n.item < kFirstNoItem && n.count >= 1 && n.count < 1000) out.push_back(n);
    }
    std::stable_sort(out.begin(), out.end(), [](const QuestNeed& a, const QuestNeed& b) {
        return std::tuple(a.quest, a.step, a.place) < std::tuple(b.quest, b.step, b.place);
    });
    return out;
}

std::string need_name(const QuestNeed& need, const std::map<uint32_t, std::string>& wordings, const std::string& item) {
    const auto w = wordings.find(need.text);
    if (need.text <= 1 || w == wordings.end()) return item;
    std::string s = w->second.substr(0, w->second.find('<'));  // "Stamps: <ENEMY_NUM>/<REQ_NUM>"
    static const std::string kWide = "\xef\xbc\x9a";  // the colon of Japanese and Chinese
    for (;;) {
        if (s.size() >= 3 && s.compare(s.size() - 3, 3, kWide) == 0) s.resize(s.size() - 3);
        else if (!s.empty() && std::strchr(" :(\n\r\t", s.back())) s.pop_back();
        else break;
    }
    return s.empty() ? item : s;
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

std::vector<CodeRef> code_refs(uint64_t address, const uint32_t* code, size_t count) {
    std::vector<CodeRef> out;
    for (size_t k = 0; k < count; k++) {
        const uint32_t w = code[k];
        if ((w & 0x9f000000u) != 0x90000000u) continue;
        const uint64_t at = address + 4 * k, raw = uint64_t((w >> 5 & 0x7ffff) << 2 | (w >> 29 & 3)) << 43;
        const uint64_t page = (at & ~0xfffull) + (uint64_t(int64_t(raw) >> 43) << 12);
        for (size_t j = k + 1; j < std::min(k + 9, count); j++) {
            const uint32_t v = code[j];
            if ((v >> 5 & 31) == (w & 31) && (v & 0xffc00000u) == 0x91000000u) out.push_back({address + 4 * j, page + (v >> 10 & 0xfff), false});
            else if ((v >> 5 & 31) == (w & 31) && (v & 0xffc00000u) == 0xf9400000u) out.push_back({address + 4 * j, page + (v >> 10 & 0xfff) * 8, true});
            else if ((v & 0x9f00001fu) != (0x90000000u | (w & 31))) continue;
            break;
        }
    }
    return out;
}

std::vector<uint64_t> find_code_refs(Range text, const std::vector<uint64_t>& addresses, Range numbers) {
    std::vector<uint64_t> out;
    each_block(text, 64, [&](uint64_t base, const uint8_t* p, size_t n) {
        std::vector<uint32_t> w(n / 4);
        std::memcpy(w.data(), p, w.size() * 4);
        const uint64_t end = base + std::min(n, kBlock);
        for (const CodeRef& c : code_refs(base, w.data(), w.size()))
            if (!c.loaded && std::find(addresses.begin(), addresses.end(), c.to) != addresses.end()) out.push_back(c.at);
        for (size_t k = 0; k < w.size() && base + 4 * k < end; k++) {
            if ((w[k] & 0x7fe00000u) != 0x52800000u) continue;  // movz, its low half
            for (size_t j = k + 1; j < std::min(k + 9, w.size()); j++) {
                if ((w[j] & 0x7fe0001fu) != (0x72a00000u | (w[k] & 31))) continue;  // movk, its high half
                if (numbers.has(uint64_t(w[j] >> 5 & 0xffff) << 16 | (w[k] >> 5 & 0xffff))) out.push_back(base + 4 * k);
                break;
            }
        }
        return true;
    });
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// ---- places ----

void WorldFit::add(double eye_x, double eye_z, double look_x, double look_z, double plane_x, double plane_y) {
    if (std::hypot(plane_x - last_x_, plane_y - last_y_) < 1) return;
    last_x_ = plane_x, last_y_ = plane_y, count++;
    low_[0] = std::min(low_[0], plane_x), high_[0] = std::max(high_[0], plane_x);
    low_[1] = std::min(low_[1], plane_y), high_[1] = std::max(high_[1], plane_y);
    const double rows[2][5] = {{eye_x, look_x, 1, 0, plane_x}, {eye_z, look_z, 0, 1, plane_y}};
    for (const auto& r : rows)
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) a_[i][j] += r[i] * r[j];
            b_[i] += r[i] * r[4];
        }
}

bool WorldFit::solve(double known) {
    sure = false;
    if (count < 20 || std::max(high_[0] - low_[0], high_[1] - low_[1]) < 60) return false;
    double m[4][5];
    for (int i = 0; i < 4; i++) std::copy(a_[i], a_[i] + 4, m[i]), m[i][4] = b_[i];
    for (int k = 0; k < 4; k++) {
        int best = k;
        for (int i = k + 1; i < 4; i++)
            if (std::fabs(m[i][k]) > std::fabs(m[best][k])) best = i;
        if (std::fabs(m[best][k]) < 1e-9) return false;
        std::swap(m[k], m[best]);
        for (int i = 0; i < 4; i++)
            for (int j = 4; i != k && j >= k; j--) m[i][j] -= m[k][j] * m[i][k] / m[k][k];
    }
    scale = m[0][4] / m[0][0], left = m[2][4] / m[2][2], top = m[3][4] / m[3][3];
    if (std::fabs(scale) < 0.01) return false;
    distance = m[1][4] / m[1][1] / scale;
    if (!known || std::fabs(scale / known - 1) > 0.02) return true;
    // The other three with that scale: how the plane's places, less the camera's, go with where it looks.
    const double n = count, spread = a_[1][1] - (a_[1][2] * a_[1][2] + a_[1][3] * a_[1][3]) / n;
    if (spread < 0.05 * n) return true;
    const double x = b_[2] - known * a_[0][2], y = b_[3] - known * a_[0][3], along = b_[1] - known * a_[0][1];
    const double look = (along - (a_[1][2] * x + a_[1][3] * y) / n) / spread;
    scale = known, distance = look / known, left = (x - look * a_[1][2]) / n, top = (y - look * a_[1][3]) / n;
    return sure = true;
}

std::vector<PlaceHit> find_places(const std::vector<Range>& ranges, const std::vector<Place2>& places, float reach, size_t each) {
    // Most of the memory is left out by the metre that x is in.
    constexpr int kHalf = 8192;
    std::vector<bool> column(2 * kHalf);
    for (const Place2& p : places)
        for (int x = int(std::floor(p.x - reach)); x <= int(std::floor(p.x + reach)); x++)
            if (x >= -kHalf && x < kHalf) column[size_t(x + kHalf)] = true;
    std::vector<PlaceHit> out;
    std::vector<size_t> seen(places.size());
    for (const Range& r : ranges)
        each_block(r, 8, [&](uint64_t base, const uint8_t* p, size_t n) {
            for (size_t k = 0; k + 12 <= n; k += 4) {
                const float x = at<float>(p + k);
                if (!(x >= -kHalf && x < kHalf) || !column[size_t(int(std::floor(x)) + kHalf)]) continue;
                const float z = at<float>(p + k + 8), y = at<float>(p + k + 4);
                if (!(std::fabs(z) < kHalf && std::fabs(y) < 2000)) continue;
                for (size_t i = 0; i < places.size(); i++) {
                    if (std::fabs(x - places[i].x) > reach || std::fabs(z - places[i].z) > reach || seen[i] >= each) continue;
                    seen[i]++, out.push_back({base + k, i, x, y, z});
                }
            }
            return true;
        });
    return out;
}

Place2 agree(std::vector<PlaceHit>& hits, const std::vector<Place2>& places, float slack) {
    std::map<std::pair<int, int>, std::map<size_t, int>> bins;
    const auto off = [&](const PlaceHit& h) { return Place2{h.x - places[h.place].x, h.z - places[h.place].z}; };
    for (const PlaceHit& h : hits) {
        const Place2 d = off(h);
        const int i = int(std::floor(d.x / slack)), j = int(std::floor(d.z / slack));
        for (int di = -1; di <= 1; di++)
            for (int dj = -1; dj <= 1; dj++) bins[{i + di, j + dj}][h.place]++;
    }
    std::pair<int, int> best;
    std::pair<size_t, int> most;
    for (const auto& [bin, by_place] : bins) {
        int all = 0;
        for (const auto& [place, count] : by_place) all += std::min(count, 20);
        if (std::pair(by_place.size(), all) > most) most = {by_place.size(), all}, best = bin;
    }
    const Place2 middle{(best.first + 0.5) * slack, (best.second + 0.5) * slack};
    std::erase_if(hits, [&](const PlaceHit& h) {
        const Place2 d = off(h);
        return std::fabs(d.x - middle.x) > 1.5 * slack || std::fabs(d.z - middle.z) > 1.5 * slack;
    });
    return middle;
}

std::vector<std::pair<uint64_t, uint64_t>> find_pointers(const std::vector<Range>& ranges, Range to, size_t limit) {
    std::vector<std::pair<uint64_t, uint64_t>> out;
    for (const Range& r : ranges)
        each_block(r, 0, [&](uint64_t base, const uint8_t* p, size_t n) {
            for (size_t k = 0; k + 8 <= n; k += 8)
                if (const uint64_t v = at<uint64_t>(p + k); to.has(v)) out.push_back({base + k, v});
            return out.size() < limit;
        });
    return out;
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
