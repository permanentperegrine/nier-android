// The change tags of nvn_incarnation.cpp (g_change_tags): what they promise to a replay that keeps lookups from earlier
// ones (handle_slot, nvn_sets.cpp). Objects and pool slots change at random between replays and during them; whenever the
// tag says "not changed after mark m", a lookup at m and at every later mark gives the same, still living, object.
//   g++ -std=c++20 -O1 -g -pthread -Iruntime/include -Iruntime/src -Iruntime/src/nvn -I<Vulkan headers>
//       tests/change_tags_test.cpp runtime/src/nvn/nvn_incarnation.cpp -o change_tags_test
#include <cstdarg>
#include <cstdio>
#include <map>
#include <random>
#include <set>

#include "nvn.h"

namespace nx {
void log(const char*, ...) {}
namespace nvn {
struct Live : Object {
    static std::set<const Object*>& all() {
        static auto& s = *new std::set<const Object*>;  // outlives the objects
        return s;
    }
    Live() { all().insert(this); }
    ~Live() override { all().erase(this); }
};
ObjectsLock& objects_lock() {
    static ObjectsLock m;
    return m;
}
std::unordered_map<uint64_t, std::unique_ptr<Object>>& objects() {
    static std::unordered_map<uint64_t, std::unique_ptr<Object>> m;
    return m;
}
static std::vector<std::pair<uint64_t, std::unique_ptr<Object>>> g_deferred;
void defer_object(std::unique_ptr<Object> o) { g_deferred.push_back({current_epoch(), std::move(o)}); }  // nvn_trace.cpp's
void drain_objects() {
    std::lock_guard lk(objects_lock());
    const uint64_t upto = replay_floor();
    std::erase_if(g_deferred, [&](const auto& d) { return d.first <= upto; });
    purge_incarnations(upto);
}
}  // namespace nvn
}  // namespace nx

using namespace nx::nvn;

int main() {
    std::mt19937 rng(5);
    constexpr uint64_t kPool = 0x5000;
    std::map<uint32_t, PoolEntry> pool;  // the slots now
    auto change = [&] {
        const uint64_t guest = 0x1000 + rng() % 60 * 0x100;
        const uint32_t id = rng() % 60;
        switch (rng() % 4) {
            case 0: {  // TextureInitialize
                std::lock_guard lk(objects_lock());
                note_replaced(guest);
                publish_locked(guest, std::make_unique<Live>());
                break;
            }
            case 1: {  // TextureFinalize
                std::lock_guard lk(objects_lock());
                note_replaced(guest);
                if (auto o = objects().find(guest); o != objects().end()) defer_object(std::move(o->second)), objects().erase(o);
                break;
            }
            case 2:  // an object without records (a pool)
                if (rng() % 2) make<Live>(guest + 1);
                else destroy(guest + 1);
                break;
            case 3: {
                std::lock_guard lk(objects_lock());
                note_pool_change(kPool, id, pool[id]);
                pool[id].has = true, pool[id].texture = rng();
                break;
            }
        }
    };
    struct Kept {
        uint64_t mark = 0;
        Object* object = nullptr;
        uint64_t texture = 0;
    };
    std::map<uint64_t, Kept> objects_kept, slots_kept;
    uint64_t good = 0, looked = 0;
    for (int submit = 0; submit < 20000; submit++) {
        for (uint32_t k = rng() % 6; k; k--) change();
        const uint64_t recorded = current_epoch();
        for (uint32_t k = rng() % 6; k; k--) change();  // the next frame's, before this one's replay
        ReplayScope replay(rng() % 8 ? recorded : 0);
        std::set<uint64_t> asked;
        for (int k = 0; k < 40; k++) {
            if (rng() % 16 == 0) change();  // during it
            const uint64_t guest = 0x1000 + rng() % 60 * 0x100 + rng() % 2;
            Object* const now = find_object(guest, replay_mark());
            looked++;
            // get<T> keeps its answers as well, for later replays too: right at a replay's first question, and alive after.
            Object* const got = get<Live>(guest);
            if (got ? !Live::all().count(got) || (asked.insert(guest).second && got != now) : now != nullptr)
                return std::printf("submit %d: get<T> gave another object\n", submit), 1;
            if (auto it = objects_kept.find(guest); it != objects_kept.end() && it->second.object &&
                changed_at(kObjectChange, guest) <= it->second.mark) {
                good++;
                if (it->second.object != now || !Live::all().count(now))
                    return std::printf("submit %d: a kept object is not the one\n", submit), 1;
            } else {
                objects_kept[guest] = {replay_mark(), now};
            }
            const uint32_t id = rng() % 60;
            PoolEntry e;
            if (!pool_entry_at(kPool, id, replay_mark(), e) || !e.has) e = pool[id];
            if (auto it = slots_kept.find(id); it != slots_kept.end() && it->second.texture &&
                changed_at(kPoolChange, kPool, id) <= it->second.mark) {
                good++;
                if (it->second.texture != e.texture) return std::printf("submit %d: a kept slot is not the one\n", submit), 1;
            } else {
                slots_kept[id] = {replay_mark(), nullptr, e.texture};
            }
        }
    }
    std::printf("ok: %llu lookups, %llu answers kept\n", (unsigned long long)looked, (unsigned long long)good);
    return good ? 0 : 1;
}
