#include "dpad.h"

#include <atomic>
#include <mutex>

#include <nx/runtime.h>

#include "gear_use.h"
#include "item_use.h"
#include "nvn/nvn_live_settings.h"
#include "platform.h"

namespace nier::dpad {

namespace {

using namespace nx;

// The player's work of each frame clears its buttons, reads the controller and then, before it looks at any of them, asks the
// camera something (main+23c260). There the pod's button is added to those held, as the game does it when it plays by itself.
constexpr uint64_t kAsksCamera = 0x567b64, kAsked = 0x23c264;
constexpr uint32_t kHeld = 0x13b8, kFire = 0x40;  // in the player's object
constexpr uint64_t kGone = 4;                     // frames without that call: the player is not at work

// The two functions that put the camera at a distance (s0) from what it looks at, before it comes to walls: behind the
// player, and with a locked target. The game has a factor of its own for the distance (main+855c50), but many places in the
// world then set the distance themselves in each frame (main+b1834), which drops that factor.
constexpr uint64_t kFollow = 0x56668c, kLocked = 0x567368;
constexpr uint64_t kCamera = 0x12b5cd8;                 // where the module keeps the camera's address
constexpr uint32_t kMode = 0x368, kIsAway = 0x114;      // in the camera
constexpr uint64_t kSettled = 90;                       // frames after a step

uint64_t g_base = 0, g_asks_camera = 0, g_follow = 0, g_locked = 0;
std::atomic<uint64_t> g_firing{0};  // the player whose pod fires, 0: none
std::atomic<int> g_distance{kGames};

// Only on the game's thread: the player to whom the button was given last, and when.
uint64_t g_given = 0, g_given_at = 0;

// For the log: what came of a step.
std::atomic<uint64_t> g_stepped{0};  // the frame of the last one, 0: told
float g_asked = 0;                   // only on the game's thread, as the next: the distance that the game asked for last, and when
uint64_t g_asked_at = 0;

bool on() { return nvn::live(nvn::Live::Dpad) != 0; }

void asks_camera_hook(CPU& c) {
    const uint64_t back = c.x[30], who = c.x[19];
    call(c, g_asks_camera);
    if (back != g_base + kAsked) return;
    const uint64_t firing = g_firing.load(std::memory_order_relaxed);
    if (!firing || who != firing || !on() || !use::in_play()) return;
    st<uint32_t>(who + kHeld, ld<uint32_t>(who + kHeld) | kFire);
    g_given = who, g_given_at = g_frame.load(std::memory_order_relaxed);
}

void distance(CPU& c, uint64_t original) {
    if (on() && own_distance(c.x[30] - g_base)) {
        g_asked = c.v[0].f32[0], g_asked_at = g_frame.load(std::memory_order_relaxed);
        c.v[0].f32[0] *= kDistances[g_distance.load(std::memory_order_relaxed)];
    }
    call(c, original);
}
void follow_hook(CPU& c) { distance(c, g_follow); }
void locked_hook(CPU& c) { distance(c, g_locked); }

void stop_firing(const char* why) {
    if (g_firing.exchange(0)) log("dpad: the pod stops firing: %s", why);
}

uint64_t filter(uint64_t buttons) {
    static std::mutex lock;
    static Taker taker;
    std::lock_guard lk(lock);
    const bool active = on();
    if (!active) stop_firing("the setting is off");
    else if (use::loading()) stop_firing("a load");
    const uint64_t pressed = taker.press(buttons & plat::kDpad, active && use::in_play());
    if (pressed == plat::kRight && g_asks_camera) {
        if (g_firing.load(std::memory_order_relaxed)) {
            stop_firing("the button");
            use::request_sound(use::kMove);
        } else if (const uint64_t who = use::player()) {
            g_firing = who;
            use::request_sound(use::kConfirm);
            log("dpad: the pod fires");
        }
    } else if ((pressed == plat::kUp || pressed == plat::kDown) && g_follow) {
        const int from = g_distance.load(std::memory_order_relaxed), to = step(from, pressed == plat::kUp);
        if (to != from) {
            g_distance = to;
            g_stepped = g_frame.load(std::memory_order_relaxed);
            use::request_sound(use::kMove);
            log("dpad: camera distance x%.2f", double(kDistances[to]));
        }
    }
    return buttons & ~taker.taken;
}

}  // namespace

void install(uint64_t base, const std::function<uint32_t(uint64_t)>& word) {
    g_base = base;
    if (fire_code_known(word)) g_asks_camera = hook_function(base + kAsksCamera, asks_camera_hook);
    if (camera_code_known(word)) {
        g_follow = hook_function(base + kFollow, follow_hook);
        g_locked = hook_function(base + kLocked, locked_hook);
    }
    log("dpad: the pod's fire %s, the camera's distance %s", g_asks_camera ? "can be kept on" : "cannot be kept on",
        g_follow ? "can be changed" : "cannot be changed");
    if (g_asks_camera || g_follow) plat::set_pad_filter(filter);
}

void tick() {
    const uint64_t who = use::player(), firing = g_firing.load(std::memory_order_relaxed);
    if (firing && who && who != firing) stop_firing("another player");
    // The game clears the button only while the player is at work. Left there in a scene, the pod would go on.
    if (g_given && g_frame.load(std::memory_order_relaxed) >= g_given_at + kGone) {
        if (g_given == who) st<uint32_t>(who + kHeld, ld<uint32_t>(who + kHeld) & ~kFire);
        g_given = 0;
    }
    const uint64_t now = g_frame.load(std::memory_order_relaxed), stepped = g_stepped.load(std::memory_order_relaxed);
    if (stepped && now >= stepped + kSettled) {
        g_stepped = 0;
        if (const uint64_t camera = ld<uint64_t>(g_base + kCamera)) {
            const bool ours = g_asked_at + 2 >= now;
            log("dpad: the camera is %.2f away, in mode %u, where the step %s (the game's distance: %.2f)", double(ld<float>(camera + kIsAway)),
                ld<uint32_t>(camera + kMode), ours ? "counts" : "does not count", ours ? double(g_asked) : 0.0);
        }
    }
}

}  // namespace nier::dpad
