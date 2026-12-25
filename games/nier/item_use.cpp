#include "item_use.h"

#include <atomic>
#include <mutex>

#include <nx/runtime.h>

#include "live_scan.h"
#include "platform.h"

namespace nier::use {

namespace {

using namespace nx;

constexpr uint64_t kPatience = 1'500'000'000ull, kShown = 4'000'000'000ull;  // ns

uint64_t g_tick = 0, g_use = 0, g_player = 0, g_manager = 0;

std::mutex g_lock;  // the request
uint32_t g_id = 0;
Answer g_answer = kNone;
uint64_t g_since = 0;
std::atomic<bool> g_waiting{false};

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
        if (live::slot_used(s) && s.id == id) n += s.count;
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
    if (!g_waiting.load(std::memory_order_relaxed)) return;
    uint32_t id;
    {
        std::lock_guard lk(g_lock);
        if (!g_waiting) return;
        id = g_id;
        g_waiting = false;  // taken: it can no longer time out
    }
    const uint64_t result = c.x[0];
    const uint32_t before = manager == ld<uint64_t>(g_manager) ? count_of(manager, id) : 0;
    uint32_t after = before, said = 0;
    if (before && run(c, g_player)) {
        said = uint32_t(run(c, g_use, manager, id));
        after = count_of(manager, id);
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
    if (!find_code([&](uint64_t at) { return at >= from && at + 4 <= to ? ld<uint32_t>(m->base + at) : 0; }, code, why))
        return log("live: items cannot be used from the panel: %s is not as expected", why);
    g_use = m->base + code.use, g_player = m->base + code.player, g_manager = m->base + code.manager;
    g_tick = hook_function(m->base + code.tick, tick_hook);
    log("live: items can be used from the panel: %d (use main+%llx, tick main+%llx)", int(g_tick != 0),
        (unsigned long long)code.use, (unsigned long long)code.tick);
}

bool ready() { return g_tick != 0; }

void request(uint32_t id) {
    if (!ready()) return;
    std::lock_guard lk(g_lock);
    if (g_answer == kWaiting) return;  // one at a time
    g_id = id, g_answer = kWaiting, g_since = plat::monotonic_ns();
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
