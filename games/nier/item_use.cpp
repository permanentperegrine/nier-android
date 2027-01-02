#include "item_use.h"

#include <algorithm>
#include <atomic>
#include <mutex>

#include <nx/runtime.h>

#include "achievement_record.h"
#include "dpad.h"
#include "gear_use.h"
#include "live_scan.h"
#include "marker_quest.h"
#include "platform.h"

namespace nier::use {

namespace {

using namespace nx;

constexpr uint64_t kPausedFrames = 4;
constexpr uint64_t kPatience = 1'500'000'000ull, kShown = 4'000'000'000ull;  // ns

uint64_t g_tick = 0, g_use = 0, g_can_use = 0, g_player = 0, g_manager = 0, g_flags = 0;

std::mutex g_lock;  // the request
uint32_t g_id = 0;
Work g_work;  // empty: use the item
Answer g_answer = kNone;
uint64_t g_since = 0;
std::atomic<bool> g_waiting{false};
std::atomic<uint64_t> g_present{0};  // the frame since which there is a player in every one that was played, 0: there is none
std::atomic<uint64_t> g_who{0};      // that player
std::atomic<uint64_t> g_played{0};  // the last frame that was played, 0: none yet

void answered(Answer a) {
    g_answer = a;
    g_since = plat::monotonic_ns();
    g_waiting = false;
}

// The counts are in front of the manager's: +0x68 points at the player's money, which the slots follow.
uint32_t count_of(uint64_t manager, uint32_t id) {
    uint32_t n = 0;
    const uint64_t money = ld<uint64_t>(manager + 0x68);
    if (!money) return 0;
    for (const live::Slot& s : live::read_slots(money + 4))
        if (live::slot_held(s) && s.id == id) n += s.count;
    return n;
}

uint64_t run(CPU& c, uint64_t fn, uint64_t a = 0, uint64_t b = 0) {
    c.x[0] = a, c.x[1] = b;
    call(c, fn);
    return c.x[0];
}

void tick_hook(CPU& c) {
    const uint64_t manager = c.x[0];
    call(c, g_tick);
    if (g_frame.load(std::memory_order_relaxed) >= g_played.load(std::memory_order_relaxed) + kPausedFrames)
        g_present.store(0, std::memory_order_relaxed);  // after a menu or a load: counted anew
    g_played.store(std::max<uint64_t>(g_frame.load(std::memory_order_relaxed), 1), std::memory_order_relaxed);
    if (g_player) {
        const uint64_t result = c.x[0], frame = std::max<uint64_t>(g_frame.load(std::memory_order_relaxed), 1);
        const uint64_t player = run(c, g_player);
        g_who.store(player, std::memory_order_relaxed);
        release_pod_button();
        dpad::tick();
        const bool there = player != 0;
        if (there && frame % 60 == 0) watch_pods(c);
        if (there && frame % 60 == 30) watch_markers(c);
        c.x[0] = result;
        if (there != (g_present.load(std::memory_order_relaxed) != 0)) {
            g_present.store(there ? frame : 0, std::memory_order_relaxed);
            static int logged = 0;
            if (logged++ < 60) log("live: %s from frame %llu", there ? "someone to play" : "nobody to play", (unsigned long long)frame);
        }
    }
    const uint64_t returned = c.x[0];
    play_sounds(c);
#if !defined(NX_PUBLIC)
    achievements::tick(c);
#endif
    c.x[0] = returned;
    if (!g_waiting.load(std::memory_order_relaxed)) return;
    uint32_t id;
    Work work;
    {
        std::lock_guard lk(g_lock);
        if (!g_waiting) return;
        id = g_id, work = std::move(g_work), g_work = nullptr;
        g_waiting = false;  // taken: it can no longer time out
    }
    const uint64_t result = c.x[0];
    if (work) {
        uint32_t flags[2];
        const uint64_t player = player_present() && !in_event(flags) ? run(c, g_player) : 0;
        const bool done = player && work(c, player);
        c.x[0] = result;
        std::lock_guard lk(g_lock);
        return answered(done ? kUsed : kRefused);
    }
    const uint32_t before = manager == ld<uint64_t>(g_manager) ? count_of(manager, id) : 0;
    uint32_t after = before, said = 0;
    if (before && run(c, g_player) && uint32_t(run(c, g_can_use, 0, id))) {
        c.v[0] = {};
        c.v[0].f32[0] = 1.0f;
        said = uint32_t(run(c, g_use, manager, id));
        after = count_of(manager, id);
        if (said) show_heal(c, run(c, g_player), id);
    }
    c.x[0] = result;
    log("live: item %u used from the panel: %u before, %u after, returned %u", id, before, after, said);
    std::lock_guard lk(g_lock);
    answered(said ? kUsed : kRefused);
}

}  // namespace

void install() {
    const LoadedModule* m = module_at(find_symbol("nnMain"));
    if (!m) return;
    const uint64_t from = m->info->text, to = from + m->info->text_size;
    Code code;
    const char* why = "";
    const auto word = [m, from, to](uint64_t at) { return at >= from && at + 4 <= to ? ld<uint32_t>(m->base + at) : 0; };
    const bool found = find_code(word, code, why);
    if (!found) log("live: items cannot be used from the panel: %s is not as expected", why);
    if (!code.tick) return;
    g_manager = m->base + code.manager, g_flags = m->base + code.flags;
    g_tick = hook_function(m->base + code.tick, tick_hook);
    if (!g_tick) log("live: the pause cannot be seen, nor items used");
    if (!found || !g_tick) return;
    g_use = m->base + code.use, g_can_use = m->base + code.can_use, g_player = m->base + code.player;
    log("live: items can be used from the panel (use main+%llx, tick main+%llx)", (unsigned long long)code.use, (unsigned long long)code.tick);
    install_gear(m->base, word);
    install_markers(m->base, word);
    dpad::install(m->base, word);
}

bool ready() { return g_use != 0; }

// No tick for some frames, and the frame's flags name one of its shorter updates (main+58f1ac): the first bit is the
// pause menu's (seen on a device), the others stop the play in the same way. Without a flag it is something else, such
// as loading. Each change is in the log with its flags.
bool paused() {
    const uint64_t played = g_played.load(std::memory_order_relaxed), flags = played ? ld<uint64_t>(g_flags) : 0;
    if (!flags) return false;
    const uint32_t a = ld<uint32_t>(flags), b = ld<uint32_t>(flags + 4);
    const bool stopped = g_frame.load(std::memory_order_relaxed) >= played + kPausedFrames;
    const bool now = stopped && ((a & 0x80000018u) || (b & 0x40000000u));
    static std::atomic<int> last{0};
    const int state = now ? 2 : stopped ? 1 : 0;
    if (last.exchange(state) != state)
        log("live: %s at frame %llu, flags %08x %08x", now ? "paused" : stopped ? "stopped, not paused" : "playing",
            (unsigned long long)g_frame.load(), a, b);
    return now;
}

bool watched() { return g_played.load(std::memory_order_relaxed) && ready(); }

uint64_t items() {
    uint64_t manager = 0, money = 0;
    if (!g_played.load(std::memory_order_relaxed) || !live::read_memory(g_manager, &manager, 8) || !manager ||
        !live::read_memory(manager + 0x68, &money, 8)) return 0;
    return money ? money + 4 : 0;
}

uint64_t player() { return g_who.load(std::memory_order_relaxed); }

bool player_present() {
    const uint64_t since = g_present.load(std::memory_order_relaxed), played = g_played.load(std::memory_order_relaxed);
    return since && played >= since + 60 && g_frame.load(std::memory_order_relaxed) < played + kPausedFrames;
}

bool in_play() {
    uint32_t flags[2];
    return g_present.load(std::memory_order_relaxed) &&
           g_frame.load(std::memory_order_relaxed) < g_played.load(std::memory_order_relaxed) + kPausedFrames && !in_event(flags);
}

// Any of these flags: with them the game has no pause menu but only the pause (main+63141c). The last, 0x2000, was set
// during a scene in the engine on a device, and in none of the pauses, loads and returns to play in the logs. The other two
// have not been seen; with them the code also leaves out notices and marks on the map, and seems to offer to skip
// (main+631184, +6c8164, +7cf270). The play itself goes on meanwhile.
bool in_event(uint32_t (&flags)[2]) {
    const uint64_t at = g_played.load(std::memory_order_relaxed) ? ld<uint64_t>(g_flags) : 0;
    flags[0] = at ? ld<uint32_t>(at) : 0, flags[1] = at ? ld<uint32_t>(at + 4) : 0;
    return (flags[0] & 0x60002000u) != 0;
}

bool loading() {
    const uint64_t played = g_played.load(std::memory_order_relaxed), flags = played ? ld<uint64_t>(g_flags) : 0;
    return flags && g_frame.load(std::memory_order_relaxed) >= played + kPausedFrames &&
           load_flags(ld<uint32_t>(flags + 4), ld<uint32_t>(flags + 0x24));
}

void request(uint32_t id) { request_work(id, nullptr); }

void request_work(uint32_t id, Work work) {
    if (!ready()) return;
    std::lock_guard lk(g_lock);
    if (g_answer == kWaiting) return;  // one at a time
    if (paused()) return g_id = id, answered(kPaused);
    g_id = id, g_work = std::move(work), g_answer = kWaiting, g_since = plat::monotonic_ns();
    g_waiting = true;
}

Answer answer(uint32_t& id) {
    std::lock_guard lk(g_lock);
    const uint64_t passed = plat::monotonic_ns() - g_since;
    if (g_waiting && passed > kPatience) answered(kPaused);
    else if (g_answer != kWaiting && passed > kShown) g_answer = kNone;
    id = g_id;
    return g_answer;
}

}  // namespace nier::use
