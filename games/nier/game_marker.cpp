#include "game_marker.h"

#include <cmath>

#include <nx/runtime.h>

#include "gear_use.h"
#include "item_use.h"
#include "live_scan.h"

namespace nier::use {

namespace {

using namespace nx;

// Offsets in the main module; game_marker_code_known() has looked at the code that uses them.
constexpr uint64_t kSet = 0x61ad60;      // (the map's things, its place, an icon's object or 0, and that one's kind)
constexpr uint64_t kRemove = 0x61ae10;   // (the map's things)
constexpr uint64_t kRay = 0x881a8c;      // (the ground, what it hit, from, to, what counts)
constexpr uint64_t kPlay = 0x8c5ca0;     // (a sound's name, 0)
constexpr uint64_t kSoundSet = 0xf92935, kSoundRemove = 0xfa3c5a;
// Of the pointers to the map's things, to the marker, to the ground, and to what the player has chosen.
constexpr uint64_t kThings = 0x12b7948, kMarker = 0x12c25c8, kGround = 0x12c20e0, kOptions = 0x12b5d10;
constexpr uint64_t kHeight = 0x54;       // of the one played, whose place is at 0x50
constexpr uint64_t kIsSet = 0x10;        // of the marker, whose place is at 0
constexpr uint64_t kHiddenAt = 0x38964;  // map_store.h's kOptionsAt
constexpr int kHiddenBit = 10;           // from the top

uint64_t g_base = 0;

bool sound(CPU& c, uint64_t name) {
    c.x[0] = g_base + name, c.x[1] = 0;
    call(c, g_base + kPlay);
    return true;
}

uint64_t address(const void* p) { return reinterpret_cast<uint64_t>(p); }

}  // namespace

void install_game_marker(uint64_t base, const std::function<uint32_t(uint64_t)>& word) {
    if (game_marker_code_known(word)) g_base = base;
    log("live: the game's own marker on the map: %s", g_base ? "can be set" : "left alone, unexpected code");
}

bool game_marker_ready() { return g_base && ready(); }

bool game_marker(float& x, float& z) {
    uint64_t marker = 0, options = 0;
    uint32_t set = 0, hidden = 0;
    if (!g_base || !live::read_memory(g_base + kMarker, &marker, 8) || !marker || !live::read_memory(marker + kIsSet, &set, 4) || !set ||
        !live::read_memory(g_base + kOptions, &options, 8) || !options || !live::read_memory(options + kHiddenAt, &hidden, 4) ||
        (hidden >> (31 - kHiddenBit) & 1))
        return false;
    return live::read_memory(marker, &x, 4) && live::read_memory(marker + 8, &z, 4) && std::isfinite(x) && std::isfinite(z);
}

void set_game_marker(float x, float z) {
    if (!g_base) return;
    request_work(kGearRequest, [x, z](CPU& c, uint64_t player) {
        alignas(16) float from[4] = {x, 1000, z, 1}, to[4] = {x, -1000, z, 1}, at[4] = {x, ld<float>(player + kHeight), z, 1};
        alignas(16) float hit[0x80 / 4] = {};
        alignas(16) uint32_t what[8] = {0, 0x10, ~0u, 0, 0, 1};
        c.x[0] = ld<uint64_t>(g_base + kGround), c.x[1] = address(hit), c.x[2] = address(from), c.x[3] = address(to), c.x[4] = address(what);
        call(c, g_base + kRay);
        const bool ground = uint32_t(c.x[0]) != 0 && std::isfinite(hit[1]);
        if (ground) at[1] = hit[1];
        else if (!(std::fabs(at[1]) < 1000)) at[1] = 0;
        c.x[0] = ld<uint64_t>(g_base + kThings), c.x[1] = address(at), c.x[2] = 0, c.x[3] = 0;
        call(c, g_base + kSet);
        log("live: the game's marker is set at %.1f %.1f %.1f%s", double(at[0]), double(at[1]), double(at[2]), ground ? "" : ", no ground found there");
        return sound(c, kSoundSet);
    });
}

void remove_game_marker() {
    if (!g_base) return;
    request_work(kGearRequest, [](CPU& c, uint64_t) {
        c.x[0] = ld<uint64_t>(g_base + kThings);
        call(c, g_base + kRemove);
        log("live: the game's marker is removed");
        return sound(c, kSoundRemove);
    });
}

}  // namespace nier::use
