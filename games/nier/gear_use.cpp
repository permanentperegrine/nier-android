#include "gear_use.h"

#include <algorithm>
#include <atomic>

#include <nx/runtime.h>

#include "item_use.h"

namespace nier::use {

namespace {

using namespace nx;

// Offsets in the main module; gear_code_known() has looked at the code that uses them.
constexpr uint64_t kData = 0x12b5d10;      // the address of the player's data, which is a save's from 0xc on
constexpr uint64_t kInventory = 0x12bca70; // the address of an object that starts with that of the save's block at 0x3056c
constexpr uint64_t kBusyHands = 0x12c2f50; // the address of a flag with which the menu leaves out one of the calls
constexpr uint64_t kNewWeapons = 0x225dac, kWeaponsDone = 0x258b38, kEffects = 0x6610cc, kRefresh = 0x22d764,
                   kNewPrograms = 0x2598d8, kHasPod = 0x604e30;
constexpr uint64_t kTakeWeapons = 0x2d8;   // in the table of the player's virtual functions
constexpr uint32_t kSaveStart = 0xc, kSets = 0x386f4, kSetsSize = 20, kLoadout = 0x324b4, kInventoryAt = 0x3056c, kPodPrograms = 0x38734;

uint64_t g_base = 0;
std::atomic<uint32_t> g_pods{0};  // a bit for each that the player has

void run(CPU& c, uint64_t fn, uint64_t a, uint64_t b = 0) {
    c.x[0] = a, c.x[1] = b;
    call(c, fn);
}

void show_weapons(CPU& c, uint64_t player) {
    run(c, g_base + kNewWeapons, player);
    if (!ld<uint32_t>(ld<uint64_t>(g_base + kBusyHands))) run(c, ld<uint64_t>(ld<uint64_t>(player) + kTakeWeapons), player);
    run(c, g_base + kWeaponsDone, player);
}

bool apply(CPU& c, uint64_t player, const Change& change) {
    const uint64_t save = ld<uint64_t>(g_base + kData) - kSaveStart, inventory = ld<uint64_t>(g_base + kInventory);
    live::Gear gear;
    if (ld<uint64_t>(inventory) != save + kInventoryAt || !live::read_gear([&](uint32_t at) { return ld<uint32_t>(save + at); }, gear)) {
        log("live: gear: the player's data is not as expected");
        return false;
    }
    const int who = sets_of(ld<uint32_t>(player + kEntityKind));
    if (who < 0) return false;
    if (change.what == Change::kLoadout) {
        if (!has_os_chip(gear, change.id)) return false;
        st<uint32_t>(save + kLoadout, change.id);
        run(c, g_base + kEffects, inventory, change.id);
        run(c, g_base + kRefresh, player);
        return true;
    }
    if (change.what == Change::kProgram) {
        const bool owned = std::any_of(gear.programs.begin(), gear.programs.end(), [&](const auto& p) { return p.id == change.id; });
        if (!owned || !has_pod(change.set)) return false;
        st<uint32_t>(save + kPodPrograms + 4 * change.set, change.id - live::kFirstProgram);
        run(c, g_base + kNewPrograms, player);
        return true;
    }
    if (change.what == Change::kSet) {
        if (change.set > 1 || ld<uint32_t>(player + kSetInUse) > 1) return false;
        st<uint32_t>(player + kSetInUse, change.set);
        show_weapons(c, player);
        return true;
    }
    if (!can_equip(gear, who, change)) return false;
    uint32_t(&set)[2] = gear.sets[who].weapon[change.set];
    equip(set, change.slot, change.id);
    for (uint32_t k = 0; k < 2; k++) st<uint32_t>(save + kSets + uint32_t(who) * kSetsSize + 8 * change.set + 4 * k, set[k]);
    show_weapons(c, player);
    return true;
}

}  // namespace

void install_gear(uint64_t base, const std::function<uint32_t(uint64_t)>& word) {
    if (gear_code_known(word)) g_base = base;
    log("live: weapons, chip sets and programs %s from the panel", g_base ? "can be changed" : "cannot be changed: the code is not as expected");
}

bool has_pod(uint32_t pod) { return pod < live::Gear::kPods && g_pods.load(std::memory_order_relaxed) >> pod & 1; }

void watch_pods(CPU& c) {
    if (!g_base) return;
    uint32_t pods = 0;
    for (uint32_t k = 0; k < live::Gear::kPods; k++) {
        run(c, g_base + kHasPod, k);
        if (uint32_t(c.x[0])) pods |= 1u << k;
    }
    if (g_pods.exchange(pods) != pods) log("live: gear: pods %x", pods);
}

bool gear_ready() { return g_base && ready(); }

void request_change(const Change& change) {
    if (!gear_ready()) return;
    request_work(kGearRequest, [change](CPU& c, uint64_t player) {
        const bool done = apply(c, player, change);
        log("live: gear: change %u, set %u, place %u, number %u: %s", change.what, change.set, change.slot, change.id, done ? "made" : "refused");
        return done;
    });
}

}  // namespace nier::use
