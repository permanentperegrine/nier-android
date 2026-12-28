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

// A factor that the follow camera multiplies its distance by, before it comes to walls. It is asked for in two places there.
constexpr uint64_t kFactor = 0x855c50, kFactorFirst = 0x556be0, kFactorEach = 0x5572a0;

uint64_t g_base = 0, g_asks_camera = 0, g_factor = 0;
std::atomic<uint64_t> g_firing{0};  // the player whose pod fires, 0: none
std::atomic<int> g_distance{kGames};

// Only on the game's thread: the player to whom the button was given last, and when.
uint64_t g_given = 0, g_given_at = 0;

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

void factor_hook(CPU& c) {
    const uint64_t back = c.x[30];
    call(c, g_factor);
    if ((back == g_base + kFactorEach || back == g_base + kFactorFirst) && on())
        c.v[0].f32[0] *= kDistances[g_distance.load(std::memory_order_relaxed)];
}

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
    } else if ((pressed == plat::kUp || pressed == plat::kDown) && g_factor) {
        const int from = g_distance.load(std::memory_order_relaxed), to = step(from, pressed == plat::kUp);
        if (to != from) {
            g_distance = to;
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
    if (camera_code_known(word)) g_factor = hook_function(base + kFactor, factor_hook);
    log("dpad: the pod's fire %s, the camera's distance %s", g_asks_camera ? "can be kept on" : "cannot be kept on",
        g_factor ? "can be changed" : "cannot be changed");
    if (g_asks_camera || g_factor) plat::set_pad_filter(filter);
}

void tick() {
    const uint64_t who = use::player(), firing = g_firing.load(std::memory_order_relaxed);
    if (firing && who && who != firing) stop_firing("another player");
    // The game clears the button only while the player is at work. Left there in a scene, the pod would go on.
    if (g_given && g_frame.load(std::memory_order_relaxed) >= g_given_at + kGone) {
        if (g_given == who) st<uint32_t>(who + kHeld, ld<uint32_t>(who + kHeld) & ~kFire);
        g_given = 0;
    }
}

}  // namespace nier::dpad
