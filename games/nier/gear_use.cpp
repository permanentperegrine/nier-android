#include "gear_use.h"

#include <algorithm>
#include <atomic>
#include <chrono>

#include <nx/runtime.h>

#include "item_use.h"
#include "platform.h"

namespace nier::use {

namespace {

using namespace nx;

// Offsets in the main module; gear_code_known() has looked at the code that uses them.
constexpr uint64_t kData = 0x12b5d10;      // the address of the player's data, which is a save's from 0xc on
constexpr uint64_t kInventory = 0x12bca70; // the address of an object that starts with that of the save's block at 0x3056c
constexpr uint64_t kBusyHands = 0x12c2f50; // the address of a flag with which the menu leaves out one of the calls
constexpr uint64_t kNewWeapons = 0x225dac, kWeaponsDone = 0x258b38, kEffects = 0x6610cc, kRefresh = 0x22d764,
                   kNewPrograms = 0x2598d8, kHasPod = 0x604e30, kTakeSet = 0x2ac2a8;
constexpr uint64_t kTakeWeapons = 0x2d8;   // in the table of the player's virtual functions
constexpr uint32_t kSaveStart = 0xc, kSets = 0x386f4, kSetsSize = 20, kLoadout = 0x324b4, kInventoryAt = 0x3056c, kPodPrograms = 0x38734;

uint64_t g_base = 0;
std::atomic<uint32_t> g_pods{0};  // a bit for each that the player has

// Another pod is taken as with the controller: its button is added to those pressed in this frame, right before the game looks
// at them. So the game decides whether it can be now, and does all that belongs to it. kButtonsRead is a function that the
// player's work of each frame calls there, and nowhere else in it.
constexpr uint64_t kButtonsRead = 0x6fc008, kReturn = 0x23d458;
constexpr uint32_t kPressed = 0x13bc, kPodsShown = 0x1080c;  // in the player's object; the last: the pods to choose from are shown
constexpr uint64_t kTry = 500'000'000ull;  // ns
constexpr uint64_t kApart = 15;            // frames between two presses
uint64_t g_buttons_read = 0;
std::atomic<uint32_t> g_wanted{3};  // the pod to take, 3: none
std::atomic<uint64_t> g_until{0}, g_pressed_at{0};
uint64_t g_held = 0;  // the player's object while a button is added there
uint32_t g_button = 0;

// The game answers its button with a box on its screen that says which pod is out, the panel already does. The player's work
// leaves word for the box, kSayPod; kPodBox is the work of each frame of what shows it. A pod that came out without the
// button is no news there once kPodSaid is that one.
constexpr uint64_t kPodBox = 0x6fb4f0;
constexpr uint64_t kPodToSay = 0x12bcad8, kSayPod = 0x12bcae8, kPodSaid = 0x12c3e60;  // the addresses of these numbers
constexpr uint32_t kBox = 0xa0, kShown = 0x90, kShows = 0x9c;  // in that object: the pods' box; in the box: whether it is there
constexpr uint64_t kAnswer = 3;  // frames after the button in which word may come
uint64_t g_pod_box = 0;
std::atomic<bool> g_no_box{false};  // the last button was ours, and no word has come

void box_hook(CPU& c) {
    if (g_no_box.load(std::memory_order_acquire)) {
        const uint64_t say = ld<uint64_t>(g_base + kSayPod), box = ld<uint64_t>(c.x[0] + kBox);
        if (g_frame.load(std::memory_order_relaxed) > g_pressed_at.load(std::memory_order_relaxed) + kAnswer) {
            g_no_box.store(false, std::memory_order_relaxed);
        } else if (ld<uint32_t>(say)) {
            // One that is there already, from the controller, is to say the new pod.
            if (box && !ld<uint32_t>(box + kShown) && !ld<uint32_t>(box + kShows)) {
                st<uint32_t>(ld<uint64_t>(g_base + kPodSaid), ld<uint32_t>(ld<uint64_t>(g_base + kPodToSay)));
                st<uint32_t>(say, 0);
            }
            g_no_box.store(false, std::memory_order_relaxed);
        }
    }
    call(c, g_pod_box);
}

void buttons_hook(CPU& c) {
    const uint64_t who = c.x[0], back = c.x[30];
    call(c, g_buttons_read);
    const uint32_t wanted = g_wanted.load(std::memory_order_acquire);
    if (wanted > 2 || back != g_base + kReturn || who != player()) return;
    const uint32_t out = ld<uint32_t>(who + kPodOut);
    const bool late = plat::monotonic_ns() > g_until.load(std::memory_order_relaxed);
    const uint32_t button = pod_button(g_pods.load(std::memory_order_relaxed), out, wanted);
    if (!button || late) {
        log("live: pod %u asked for from the panel: pod %u is out", wanted, out);
        g_wanted.store(3, std::memory_order_relaxed);
        return;
    }
    const uint64_t frame = g_frame.load(std::memory_order_relaxed);
    if (ld<uint32_t>(who + kPodsShown) || frame < g_pressed_at.load(std::memory_order_relaxed) + kApart) return;
    const uint32_t pressed = ld<uint32_t>(who + kPressed);
    if (pressed & button) return;  // the player's own finger
    st<uint32_t>(who + kPressed, pressed | button);
    g_held = who, g_button = button;
    g_pressed_at.store(frame, std::memory_order_relaxed);
    g_no_box.store(g_pod_box != 0, std::memory_order_release);
}

void run(CPU& c, uint64_t fn, uint64_t a, uint64_t b = 0) {
    c.x[0] = a, c.x[1] = b;
    call(c, fn);
}

// How the game does it when the player's chip uses such an item (main+23b67c); the calls and their arguments are the same.
constexpr uint64_t kNewEffect = 0x883438, kEffectAt = 0x8834e8, kEffectOn = 0x8827c0, kEffectAlso = 0x8835ac, kStartEffect = 0x882120,
                   kObject = 0x571088;
constexpr uint64_t kAsksAlso = 0x360, kPlaySound = 0x158;  // in the table of the player's virtual functions
constexpr uint64_t kSoundOf = 0xfe4271, kSoundsFrom = 0x23b710;  // for each item: how many instructions behind this its sound is chosen
constexpr uint32_t kBody = 0x1e5c, kHealEffect = 0x19f, kHealItems = 4;
bool g_heal = false;

constexpr uint64_t kMenuSound = 0x8c5ca0, kSoundNames[kSounds] = {0xfb7cf8, 0xfc908e};
uint64_t g_sounds_base = 0;                // 0: not known, no sounds
std::atomic<uint32_t> g_sounds_wanted{0};  // a bit for each
std::atomic<int64_t> g_sounds_asked{0};    // when the last was, in ms

constexpr uint64_t kSoundsWork = 0x8c7910, kEarnedName = 0xfc29cd;  // the work of the sounds' thread in each frame; a small healing item's sound
uint64_t g_sounds_work = 0, g_earned_base = 0;
std::atomic<bool> g_earned{false};

void sounds_hook(CPU& c) {
    call(c, g_sounds_work);
    if (!g_earned.load(std::memory_order_relaxed) || !g_earned.exchange(false)) return;
    c.x[0] = g_earned_base + kEarnedName, c.x[1] = 0;
    call(c, g_earned_base + kMenuSound);
}

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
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
    if (change.what == Change::kPod) {
        if (!g_buttons_read || !has_pod(change.set)) return false;
        g_until.store(plat::monotonic_ns() + kTry, std::memory_order_relaxed);
        g_wanted.store(change.set, std::memory_order_release);
        return true;
    }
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
        // What the game does between two blows after its own button: it compares the set in use with the one in hand, lets
        // the weapons of that one vanish and those of the other appear. The menu's way would make them anew, without that.
        st<uint32_t>(player + kSetInUse, change.set);
        run(c, g_base + kTakeSet, player);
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
    g_heal = g_base && heal_code_known(word);
    if (g_base && pod_code_known(word)) g_buttons_read = hook_function(base + kButtonsRead, buttons_hook);
    log("live: another pod %s from the panel", g_buttons_read ? "can be taken" : "cannot be taken");
    if (g_buttons_read && pod_box_known(word)) g_pod_box = hook_function(base + kPodBox, box_hook);
    if (g_buttons_read && !g_pod_box) log("live: the game shows its own box for a pod taken from the panel");
    if (sounds_code_known(word)) g_sounds_base = base;
    else log("live: no menu sounds for the panel");
    if (earned_code_known(word)) {
        g_earned_base = base;
        g_sounds_work = hook_function(base + kSoundsWork, sounds_hook);
    }
    log("live: achievements are shown %s", g_sounds_work ? "with a sound" : "without a sound: the code is not as expected");
    if (!g_heal) log("live: healing items are used from the panel without their light");
}

void request_earned_sound() {
    if (g_sounds_work) g_earned = true;
}

void request_sound(Sound s) {
    if (!g_sounds_base || s >= kSounds) return;
    g_sounds_asked = now_ms();
    g_sounds_wanted.fetch_or(1u << s, std::memory_order_relaxed);
}

void play_sounds(CPU& c) {
    if (!g_sounds_wanted.load(std::memory_order_relaxed)) return;
    const uint32_t wanted = g_sounds_wanted.exchange(0, std::memory_order_relaxed);
    if (now_ms() - g_sounds_asked > 250) return;  // of a tap while the game was paused, which does not come here then
    for (uint32_t k = 0; k < kSounds; k++)
        if (wanted >> k & 1) run(c, g_sounds_base + kMenuSound, g_sounds_base + kSoundNames[k]);
}

void show_heal(CPU& c, uint64_t player, uint32_t item) {
    if (!g_heal || !player || item >= kHealItems) return;
    alignas(16) uint8_t effect[0x200] = {};
    alignas(16) uint64_t handle = 1;
    const uint64_t at = reinterpret_cast<uint64_t>(effect);
    const auto virtual_function = [&](uint64_t k) { return ld<uint64_t>(ld<uint64_t>(player) + k); };
    run(c, g_base + kNewEffect, at);
    c.x[2] = 0xff;
    run(c, g_base + kEffectAt, at, player);
    run(c, g_base + kObject, player + kBody);
    if (const uint64_t body = c.x[0]) {
        c.x[2] = 0xff;
        run(c, g_base + kEffectOn, at, body);
    }
    run(c, virtual_function(kAsksAlso), player);
    if (uint32_t(c.x[0])) run(c, g_base + kEffectAlso, at, 1);
    c.x[2] = at;
    run(c, g_base + kStartEffect, reinterpret_cast<uint64_t>(&handle), kHealEffect);

    static constexpr struct {
        uint64_t code, name;
    } kSounds[] = {{0x23b710, 0xfc29cd}, {0x23b76c, 0xfc29ec}, {0x23b77c, 0xfd3d31}, {0x23b78c, 0xfa666c}};
    const uint64_t chosen = kSoundsFrom + 4 * ld<uint8_t>(g_base + kSoundOf + item);
    for (const auto& s : kSounds)
        if (s.code == chosen) {
            c.x[2] = player, c.x[3] = c.x[4] = c.x[5] = 0;
            run(c, virtual_function(kPlaySound), player, g_base + s.name);
        }
    log("live: the light of item %u shown", item);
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

bool pods_ready() { return gear_ready() && g_buttons_read; }

void release_pod_button() {
    if (!g_held) return;
    if (g_held == player()) st<uint32_t>(g_held + kPressed, ld<uint32_t>(g_held + kPressed) & ~g_button);
    g_held = 0;
}

void request_change(const Change& change) {
    if (!gear_ready()) return;
    request_work(kGearRequest, [change](CPU& c, uint64_t player) {
        const bool done = apply(c, player, change);
        log("live: gear: change %u, set %u, place %u, number %u: %s", change.what, change.set, change.slot, change.id, done ? "made" : "refused");
        return done;
    });
}

}  // namespace nier::use
