// nvn_address_map.h against std::map: random inserts, erases, searches and walks, with clears between them.
#include "nvn_address_map.h"

#include <cstdio>
#include <iterator>
#include <map>
#include <random>

using namespace nx::nvn::replay;

int main() {
    std::mt19937 rng(11);
    AddressMap<uint64_t> map;
    const auto at = [](uint64_t v) { return reinterpret_cast<const uint8_t*>(v); };
    uint64_t steps = 0;
    for (int round = 0; round < 200; round++) {
        map.clear();
        std::map<uint64_t, uint64_t> want;
        std::map<uint64_t, uint64_t*> where;  // a value never moves
        const uint64_t span = round % 3 ? 4000 : 200000;
        uint64_t rising = 1;
        const auto bad = [&](const char* what) { return std::printf("round %d: %s\n", round, what), 1; };
        for (int k = 0; k < 3000; k++, steps++) {
            const uint64_t key = round % 5 == 0 ? rising += 1 + rng() % 3 : 1 + rng() % span;
            const uint32_t what = rng() % 10;
            if (what < 6) {
                uint64_t* v = map.put(at(key), k);
                if (*v != uint64_t(k)) return bad("another value");
                if (want.count(key) && where[key] != v) return bad("a value moved");
                want[key] = k, where[key] = v;
            } else if (what == 6) {
                map.erase(at(key)), want.erase(key);
            } else if (what == 7) {  // erased on a walk backwards, as dedup_invalidate does
                auto w = want.lower_bound(key);
                auto p = map.lower_bound(at(key));
                for (int n = 0; n < 5 && w != want.begin(); n++) {
                    if (p == map.begin()) return bad("the walk ends early");
                    --w, p = map.prev(p);
                    if (map.key(p) != at(w->first) || map.value(p) != w->second) return bad("another entry on the walk");
                    if (rng() % 2) w = want.erase(w), p = map.erase(p);
                }
            }
            const auto w = want.lower_bound(key);
            const auto p = map.lower_bound(at(key));
            if ((w == want.end()) != (p == map.end())) return bad("an end");
            if (w != want.end() && (map.key(p) != at(w->first) || &map.value(p) != where[w->first])) return bad("another entry");
            uint64_t* const v = map.find(at(key));
            if ((v != nullptr) != (want.count(key) != 0) || (v && *v != want[key])) return bad("find");
            if (map.empty() != want.empty()) return bad("empty");
        }
        auto p = map.end();
        for (auto w = want.rbegin(); w != want.rend(); ++w) {
            p = map.prev(p);
            if (map.key(p) != at(w->first) || map.value(p) != w->second) return bad("another entry at the end");
        }
        if (p != map.begin()) return bad("too many entries");
    }
    std::printf("ok: %llu steps\n", (unsigned long long)steps);
    return 0;
}
