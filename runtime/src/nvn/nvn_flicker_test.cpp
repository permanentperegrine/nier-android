// NX_PERF_TEST=3, the launcher's "Flicker test". On a Thor the soft light under a tent in NieR's desert was missing in
// single frames, but only after walking there (docs/nvn/android-perf/THOR-2612.md). The player stands still where it
// flickers, and one run answers two questions:
// - with what does it stop: the replay's settings change every 5 s (kVariants), and each gets its count;
// - where does it start: 18 lines of every large picture the submit drew are copied back, and with them the buffers
//   their last draw and the dispatches read. A frame where a part is unlike both its neighbours, which are like each other,
//   is logged with all the pictures (in the order they were drawn) and buffers that this is true of.
#include "nvn_flicker_test.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

#include "nvn_draw_state.h"
#include "nvn_readback.h"
#include "platform.h"

namespace nx::nvn {

using namespace vk;
using replay::g_state;

namespace {

struct Variant {
    const char* name;
    bool no_early, game_waits, no_carry, no_keep;
};
constexpr Variant kVariants[] = {
    {"as set", false, false, false, false},
    {"nothing queued early", true, false, false, false},
    {"the game waits for the replay", false, true, false, false},
    {"compute results waited for", false, false, true, false},
    {"geometry copied every frame", false, false, false, true},
    {"all four", true, true, true, true},
};
constexpr int kVariantCount = int(std::size(kVariants));
constexpr uint64_t kStep = 5'000'000'000ull;
constexpr int kSettle = 30;  // frames left out after a change
constexpr int kLines = 18, kColumns = 32, kCells = kLines * kColumns;
constexpr int kLeast = 6;            // cells that make a picture different
constexpr size_t kPictures = 20;     // per submit
constexpr uint64_t kBytes = 12288;   // of a buffer
constexpr uint64_t kResult = 65536;  // larger compute results are not followed

std::atomic<int> g_variant{0};
uint64_t g_step_from = 0;
int g_settle = kSettle;

using Cells = std::array<float, kCells>;

// ---- the last three frames of one thing, and what was only in the middle one ---------------------------------------

struct Picture {
    uint64_t serial = 0;
    uint32_t w = 0, h = 0;  // of the viewport: another resolution moves everything
    Cells cells{};
};
struct PictureTrack {
    Picture last[2];  // the older one first
};
struct BufferTrack {
    std::vector<uint8_t> last[2];
    uint64_t serial[2] = {};
};

struct Event {
    int variant = 0;
    bool counted = false;
    bool shown = false;     // the presented picture was different
    std::vector<std::pair<int, std::string>> pictures;  // draw order, what
    std::vector<std::string> buffers;
};

std::mutex& g_lock = *new std::mutex;  // everything below
std::map<uint64_t, Event> g_events;    // by the submit's serial
std::map<std::string, PictureTrack> g_pictures;
std::map<std::string, BufferTrack> g_buffers;
struct Sum {
    uint64_t frames = 0, shown = 0, drawn = 0;
    std::map<std::string, uint64_t> first;  // the first picture that was different, in the order they are drawn
};
Sum g_sums[kVariantCount];
int g_logged = 0, g_logged_step = 0;  // all, and since the setting changed: the walk there must not use them up

uint64_t g_serial = 0;  // of the submit being replayed, or the last one

// The submit's targets, in the order of the last draw into each.
struct Target {
    uint64_t texture;
    std::string fs;
    int at = 0;  // colour target
    uint32_t w = 0, h = 0;
    int order = 0;
    uint32_t draws = 0;
};
std::vector<Target> g_targets;
int g_order = 0;
int g_dispatches = 0;

struct Copy {
    Readback r;
    uint64_t of = 0;  // the submit it belongs to
    int order = 0;
    uint32_t w = 0, h = 0, bytes = 4;
    VkFormat format = VK_FORMAT_UNDEFINED;
    std::string name;
};
std::vector<std::unique_ptr<Copy>> g_copies;

uint32_t texel_bytes(VkFormat f) {
    switch (f) {
        case VK_FORMAT_R8_UNORM: return 1;
        case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_B8G8R8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_SRGB: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return 4;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
        default: return 0;  // not followed
    }
}

// A texel as 0..255. Light has no upper end: the dark half of the scale is for what is under 0.1.
float small_float(uint32_t bits, int mantissa) {
    const uint32_t e = bits >> mantissa & 31, m = bits & ((1u << mantissa) - 1);
    const float v = e ? std::ldexp(1.0f + float(m) / float(1u << mantissa), int(e) - 15) : std::ldexp(float(m) / float(1u << mantissa), -14);
    return 255.0f * v / (v + 0.1f);
}
float texel(const uint8_t* p, VkFormat f) {
    if (f == VK_FORMAT_R8_UNORM) return p[0];
    if (f == VK_FORMAT_R16G16B16A16_SFLOAT) {
        uint16_t v[3];
        std::memcpy(v, p, 6);
        return (small_float(v[0] & 0x7fff, 10) + small_float(v[1] & 0x7fff, 10) + small_float(v[2] & 0x7fff, 10)) / 3;
    }
    uint32_t v;
    std::memcpy(&v, p, 4);
    if (f == VK_FORMAT_B10G11R11_UFLOAT_PACK32)
        return (small_float(v & 0x7ff, 6) + small_float(v >> 11 & 0x7ff, 6) + small_float(v >> 22, 5)) / 3;
    if (f == VK_FORMAT_A2B10G10R10_UNORM_PACK32) return float((v & 1023) + (v >> 10 & 1023) + (v >> 20 & 1023)) / 12;
    return float((v & 255) + (v >> 8 & 255) + (v >> 16 & 255)) / 3;
}

// Cells of b that are unlike a and c while those two are alike.
int single_cells(const Cells& a, const Cells& b, const Cells& c, float& change) {
    int n = 0;
    change = 0;
    for (int k = 0; k < kCells; k++) {
        const float x = b[k] - a[k], y = b[k] - c[k], still = std::fabs(a[k] - c[k]);
        if (x * y <= 0 || std::min(std::fabs(x), std::fabs(y)) < 4 || still * 3 > std::fabs(x)) continue;
        n++, change += x;
    }
    if (n) change /= float(n);
    return n;
}

// The first number of b that is unlike a and c while those two are alike: its index, or -1.
int single_word(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const std::vector<uint8_t>& c, float (&v)[3]) {
    if (a.size() != b.size() || b.size() != c.size()) return -1;
    if (std::memcmp(a.data(), b.data(), a.size()) == 0) return -1;
    for (size_t k = 0; k + 4 <= a.size(); k += 4) {
        uint32_t w[3];
        std::memcpy(&w[0], &a[k], 4), std::memcpy(&w[1], &b[k], 4), std::memcpy(&w[2], &c[k], 4);
        if (w[0] == w[1] || w[1] == w[2]) continue;
        for (int j = 0; j < 3; j++) {
            std::memcpy(&v[j], &w[j], 4);
            const uint32_t e = w[j] >> 23 & 255;
            if ((e < 40 || e == 255) && w[j]) v[j] = float(int32_t(w[j]));  // a whole number (or flags), not a float
        }
        const float x = v[1] - v[0], y = v[1] - v[2];
        const float size = std::max({std::fabs(v[0]), std::fabs(v[1]), std::fabs(v[2]), 1e-3f});
        if (x * y > 0 && std::min(std::fabs(x), std::fabs(y)) > 0.05f * size && std::fabs(v[0] - v[2]) * 3 <= std::fabs(x)) return int(k / 4);
    }
    return -1;
}

// ---- under g_lock ----

void buffer_seen(const std::string& name, uint64_t serial, const uint8_t* p, uint64_t size) {
    if (g_buffers.size() > 400 && !g_buffers.count(name)) return;
    BufferTrack& t = g_buffers[name];
    if (t.serial[1] == serial) return;
    std::vector<uint8_t> now(p, p + size);
    float v[3];
    if (const int at = t.serial[0] ? single_word(t.last[0], t.last[1], now, v) : -1; at >= 0)
        if (auto e = g_events.find(t.serial[1]); e != g_events.end() && e->second.buffers.size() < 12) {
            char text[160];
            std::snprintf(text, sizeof text, "%s word %d: %g, %g, %g", name.c_str(), at, v[0], v[1], v[2]);
            e->second.buffers.push_back(text);
        }
    t.last[0].swap(t.last[1]), t.last[1].swap(now);
    t.serial[0] = t.serial[1], t.serial[1] = serial;
}

void picture_seen(const Copy& c) {
    Picture now;
    now.serial = c.of, now.w = c.w, now.h = c.h;
    const auto* p = reinterpret_cast<const uint8_t*>(c.r.texels);
    std::array<uint32_t, kCells> n{};
    const uint32_t width = uint32_t(c.r.width);
    for (int y = 0; y < kLines; y++)
        for (uint32_t x = 0; x < width; x += 4) {
            const size_t cell = size_t(y) * kColumns + size_t(x) * kColumns / width;
            now.cells[cell] += texel(p + (size_t(y) * width + x) * c.bytes, c.format), n[cell]++;
        }
    for (int k = 0; k < kCells; k++) now.cells[k] /= float(std::max(1u, n[k]));
    PictureTrack& t = g_pictures[c.name];
    const Picture &a = t.last[0], &b = t.last[1];
    float change = 0;
    if (a.serial && a.w == b.w && a.h == b.h && b.w == now.w && b.h == now.h)
        if (const int cells = single_cells(a.cells, b.cells, now.cells, change); cells >= kLeast)
            if (auto e = g_events.find(b.serial); e != g_events.end()) {
                char text[160];
                std::snprintf(text, sizeof text, "%s %d%% (%+.0f)", c.name.c_str(), std::max(1, cells * 100 / kCells), change);
                e->second.pictures.push_back({c.order, text});
                if (c.order == INT32_MAX) e->second.shown = true;
            }
    t.last[0] = t.last[1], t.last[1] = now;
}

void report() {
    log("flicker test: frames unlike both their neighbours, per setting (standing still):");
    for (int k = 0; k < kVariantCount; k++) {
        const Sum& s = g_sums[k];
        std::string first;
        std::vector<std::pair<uint64_t, std::string>> most;
        for (const auto& [name, n] : s.first) most.push_back({n, name});
        std::sort(most.rbegin(), most.rend());
        for (size_t j = 0; j < most.size() && j < 4; j++) first += (j ? ", " : "; it starts in ") + most[j].second + " x" + std::to_string(most[j].first);
        log("flicker test:   %d %s: %llu of %llu frames on the screen, %llu in any picture%s", k, kVariants[k].name,
            (unsigned long long)s.shown, (unsigned long long)s.frames, (unsigned long long)s.drawn, first.c_str());
    }
}

// Submits old enough that everything about them has arrived.
void settle_events() {
    while (g_events.size() > 24) {
        const uint64_t serial = g_events.begin()->first;
        Event e = std::move(g_events.begin()->second);
        g_events.erase(g_events.begin());
        if (!e.counted) continue;
        Sum& s = g_sums[e.variant];
        s.frames++;
        if (e.pictures.empty()) continue;
        std::sort(e.pictures.begin(), e.pictures.end());
        s.drawn++, s.shown += e.shown;
        if (e.shown) s.first[e.pictures[0].second.substr(0, e.pictures[0].second.rfind(' ', e.pictures[0].second.rfind(' ') - 1))]++;
        if (!e.shown || g_logged_step >= 8 || g_logged >= 600) continue;
        g_logged++, g_logged_step++;
        std::string text;
        for (const auto& [order, what] : e.pictures) text += (text.empty() ? "" : "; ") + what;
        log("flicker test: submit %llu, setting %d: %s", (unsigned long long)serial, e.variant, text.c_str());
        text.clear();
        for (const std::string& b : e.buffers) text += (text.empty() ? "" : "; ") + b;
        if (!text.empty()) log("flicker test:   buffers: %s", text.c_str());
    }
}

void collect() {
    for (;;) {  // oldest first
        Copy* next = nullptr;
        for (auto& c : g_copies)
            if (readback_done(c->r) && (!next || c->of < next->of)) next = c.get();
        if (!next) break;
        picture_seen(*next);
        next->r.busy = false;
    }
    settle_events();
}

void copy_lines(VkCommandBuffer cb, GpuImage& img, const std::string& name, int order, uint32_t w, uint32_t h) {
    const uint32_t bytes = texel_bytes(img.format);
    if (!bytes || !img.image || img.layout == VK_IMAGE_LAYOUT_UNDEFINED || w > img.width || h > img.height || h < uint32_t(kLines)) return;
    Copy* c = nullptr;
    for (auto& k : g_copies)
        if (!k->r.busy) { c = k.get(); break; }
    if (!c) {
        if (g_copies.size() >= 6 * (kPictures + 1)) return;  // the GPU is far behind
        g_copies.push_back(std::make_unique<Copy>()), c = g_copies.back().get();
    }
    const uint64_t size = uint64_t(img.width) * kLines * bytes;
    if (c->r.size < size && !readback_make(c->r, std::max<uint64_t>(size, 1920ull * kLines * 4))) return;
    const VkImageLayout back = img.layout;
    transition(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy lines[kLines]{};
    for (int y = 0; y < kLines; y++) {
        lines[y].bufferOffset = uint64_t(y) * w * bytes;
        lines[y].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        lines[y].imageOffset = {0, int32_t((2 * uint32_t(y) + 1) * h / (2 * kLines)), 0};
        lines[y].imageExtent = {w, 1, 1};
    }
    p_vkCmdCopyImageToBuffer(cb, img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, c->r.buffer, kLines, lines);
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
    transition(cb, img, back);
    c->r.busy = true, c->r.serial = frame_recording_serial(), c->r.width = int(w), c->r.height = kLines;
    c->of = g_serial, c->order = order, c->w = w, c->h = h, c->bytes = bytes, c->format = img.format, c->name = name;
}

// The buffers of a stage as the replay reads them now.
void stage_buffers(const std::string& who, int stage) {
    for (int k = 0; k < 18; k++)
        if (const replay::Range& r = g_state.uniforms[stage][k]; r.address && r.size)
            if (const uint8_t* p = replay::guest_bytes(r.address))
                buffer_seen(who + " uniform " + std::to_string(k), g_serial, p, std::min(r.size, kBytes) & ~3ull);
    for (int k = 0; k < 16; k++)
        if (const replay::Range& r = g_state.storage[stage][k]; r.address && r.size && !replay::written_overlaps(replay::guest_bytes(r.address), r.size))
            if (const uint8_t* p = replay::guest_bytes(r.address))
                buffer_seen(who + " storage " + std::to_string(k), g_serial, p, std::min(r.size, kBytes) & ~3ull);
}

const Variant& now() { return kVariants[flicker_test_on() ? g_variant.load(std::memory_order_relaxed) : 0]; }

}  // namespace

bool flicker_test_on() {
    static const bool on = std::getenv("NX_PERF_TEST") && std::getenv("NX_PERF_TEST")[0] == '3';
    return on;
}
bool flicker_no_early() { return now().no_early; }
bool flicker_game_waits() { return now().game_waits; }
bool flicker_no_carry() { return now().no_carry; }
bool flicker_no_keep() { return now().no_keep; }

void flicker_begin_submit(uint64_t serial) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    collect();
    const uint64_t t = plat::monotonic_ns();
    if (!g_step_from) g_step_from = t;
    if (t - g_step_from >= kStep) {
        g_step_from = t, g_settle = kSettle, g_logged_step = 0;
        g_variant = (g_variant + 1) % kVariantCount;
        if (g_variant == 0) report();
    }
    if (g_settle) g_settle--;
    g_serial = serial, g_targets.clear(), g_order = 0, g_dispatches = 0;
    Event& e = g_events[serial];
    e.variant = g_variant, e.counted = !g_settle;
}

void flicker_draw(const Targets& t, const ShaderInfo* fs) {
    if (!flicker_test_on() || !fs || !t.color_count) return;
    if (!g_state.has_viewport || g_state.viewport[0] || g_state.viewport[1]) return;
    const uint32_t w = uint32_t(g_state.viewport[2]), h = uint32_t(g_state.viewport[3]);
    if (w < 600 || h < 330 || w <= h) return;
    for (uint32_t k = 0; k < std::min(t.color_count, 4u); k++) {
        if (!t.colors[k] || t.views.level[k] || t.views.layer[k]) continue;
        auto it = std::find_if(g_targets.begin(), g_targets.end(), [&](const Target& g) { return g.texture == t.colors[k]; });
        if (it == g_targets.end()) {
            if (g_targets.size() >= kPictures) continue;
            it = g_targets.insert(g_targets.end(), Target{t.colors[k], {}, int(k)});
        }
        if (it->order != g_order || it->fs != fs->hash) it->order = ++g_order;
        it->w = w, it->h = h, it->draws++;
        if (it->fs == fs->hash) continue;
        it->fs = fs->hash;
        // One draw of each shader that starts on a picture: full-screen passes are one draw anyway.
        std::lock_guard lk(g_lock);
        if (k == 0) stage_buffers("fs " + fs->hash.substr(0, 8), 1);
    }
}

void flicker_dispatch(const ShaderInfo* cs) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    stage_buffers("cs " + cs->hash.substr(0, 8) + "#" + std::to_string(g_dispatches++), 5);
}

void flicker_end_submit(VkCommandBuffer cb) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    for (const Target& t : g_targets) {
        char draws[48];
        std::snprintf(draws, sizeof draws, "draws into %llx.%d", (unsigned long long)(t.texture & 0xffffff), t.at);
        buffer_seen(draws, g_serial, reinterpret_cast<const uint8_t*>(&t.draws), 4);
        if (GpuImage* img = image_of(t.texture)) {
            char name[96];
            std::snprintf(name, sizeof name, "%llx.%d f%d fs %.8s", (unsigned long long)(t.texture & 0xffffff), t.at, int(img->format), t.fs.c_str());
            copy_lines(cb, *img, name, t.order, t.w, t.h);
        }
    }
}

void flicker_present(VkCommandBuffer cb, GpuImage& shown) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    copy_lines(cb, shown, "the screen", INT32_MAX, shown.width, shown.height);
}

void flicker_result(uint64_t serial, const uint8_t* to, const uint8_t* bytes, uint64_t size) {
    if (!flicker_test_on() || size > kResult) return;
    char name[48];
    std::snprintf(name, sizeof name, "result %llx+%llx", (unsigned long long)(uintptr_t(to) & 0xffffffff), (unsigned long long)size);
    std::lock_guard lk(g_lock);
    buffer_seen(name, serial, bytes, size & ~3ull);
}

}  // namespace nx::nvn
