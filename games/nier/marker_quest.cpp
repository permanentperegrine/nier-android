#include "marker_quest.h"

#include <algorithm>
#include <array>
#include <mutex>
#include <vector>

#include <nx/runtime.h>

#include "game_marker.h"
#include "map_store.h"
#include "minimap_marks.h"

namespace nier::use {

namespace {

using namespace nx;

// Offsets in the main module and in the object; marker_code_known() has looked at the code that uses them.
constexpr uint64_t kObjectOf = 0x61ca14;
constexpr uint64_t kQuest = 0xc8, kState = 0xcc;
constexpr uint32_t kHead = 0x20, kEntry = 0x30, kHandle = 0x10;  // of a list (map_store.h)

struct Known {
    std::array<uint32_t, 3> handle;  // an entry's words from kHandle on
    int quest;
};

uint64_t g_base = 0, g_lists = 0;
std::mutex g_lock;  // g_known
std::vector<Known> g_known;

}  // namespace

void install_markers(uint64_t base, const std::function<uint32_t(uint64_t)>& word) {
    live::MapStore store;
    const char* why = "the quest at the cursor";
    if (live::find_map_store(word, store, why) && marker_code_known(word)) g_base = base, g_lists = base + store.lists;
    log("live: the quests of the map's objectives: %s%s", g_base ? "known" : "not known, unexpected code at ", g_base ? "" : why);
    if (g_base) live::install_minimap(base, word);
    install_game_marker(base, word);
}

void watch_markers(CPU& c) {
    if (!g_base) return;
    const uint64_t store = ld<uint64_t>(g_lists);
    if (!store) return;
    const uint64_t list = store + live::kStoreOffsets[kQuestList], entries = ld<uint64_t>(list + 8), count = ld<uint64_t>(list + 16);
    std::vector<Known> now;
    if (entries != list + kHead || count > uint64_t(live::kStoreEntries)) return;
    for (uint64_t k = 0; k < count; k++) {
        const uint64_t handle = entries + k * kEntry + kHandle;
        c.x[0] = handle;
        call(c, g_base + kObjectOf);
        const uint64_t object = c.x[0];
        if (!object) continue;
        const uint32_t quest = ld<uint32_t>(object + kQuest), state = ld<uint32_t>(object + kState);
        const int number = state == uint32_t(kNewQuest) ? kNewQuest : quest_number(quest);
        now.push_back({{ld<uint32_t>(handle), ld<uint32_t>(handle + 4), ld<uint32_t>(handle + 8)}, number});
        static int logged = 0;
        const bool before = std::any_of(g_known.begin(), g_known.end(), [&](const Known& o) { return o.handle == now.back().handle && o.quest == number; });
        if (!before && logged++ < 200)
            log("live: an objective of the map's list at %.0f %.0f: quest %x, %u: q%03d", double(ld<float>(entries + k * kEntry)),
                double(ld<float>(entries + k * kEntry + 8)), quest, state, number);
    }
    std::lock_guard lk(g_lock);
    g_known = std::move(now);
}

int quest_of(const uint32_t* words) {
    std::lock_guard lk(g_lock);
    for (const Known& k : g_known)
        if (std::equal(k.handle.begin(), k.handle.end(), words + kHandle / 4)) return k.quest;
    return kNoQuest;
}

}  // namespace nier::use
