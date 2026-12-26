// NX_PERF_TEST=3, the launcher's "Flicker test". On a Thor the soft light under a tent in NieR's desert was missing in
// single frames, but only after walking there (docs/nvn/android-perf/THOR-2612.md). The player stands still where it
// flickers, and one run answers two questions:
// - with what does it stop: the replay's settings change every 5 s (kVariants), and each gets its count;
// - where does it start: 18 lines of every large picture the submit drew are copied back, and with them the buffers
//   their last draw and the dispatches read. A frame where a part is unlike both its neighbours, which are like each other,
//   is logged with all the pictures (in the order they were drawn) and buffers that this is true of.
// Its first run (build 51): the light is missing in exactly every third frame, whatever the frame rate and all the settings
// tried then, first in the scene's own picture; the light volume pass, the shadows and the occlusion before it are steady. So
// what differs is what some of the scene's draws read. "thirds": every draw and dispatch of the last frames is kept
// with its buffers and textures, and when the screen went dark at frame n, what is alike in n and n-3 but unlike in n-1, n-2 and
// n+1 (which are alike) is counted. The same for n-1 as the odd frame, which is not dark, tells chance from cause.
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
    int cap = 0;  // frames a second
};
constexpr Variant kVariants[] = {
    {"as set", false, false, false, false},
    {"at most 40 frames a second", false, false, false, false, 40},
    {"nothing early, late or kept", true, true, true, true},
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
// ---- "thirds" ----
struct Input {
    std::string name;  // stage and slot
    uint64_t address = 0, size = 0;
    int blob = -1;     // in Frame::blobs; -1: a texture (address: its handle, size: its image)
};
struct Drawn {
    std::string key;
    std::vector<Input> inputs;
};
struct Frame {
    uint64_t serial = 0;
    std::vector<Drawn> draws;
    std::map<std::string, int> keys;  // key -> index in draws
    std::map<std::string, int> seen;  // how many of a kind so far
    std::map<std::pair<uint64_t, uint64_t>, int> at;  // guest range -> blob, until it is written again
    std::vector<std::vector<uint8_t>> blobs;
    uint64_t bytes = 0;
};
std::vector<std::unique_ptr<Frame>> g_frames;  // oldest first
struct Odd {
    uint64_t dark = 0, chance = 0;
    std::string example;
};
std::map<std::string, Odd> g_odd;
int g_compared = 0;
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

// Word k of a frame's blob as single_word reads it.
bool alike(float a, float b, float size) { return std::fabs(a - b) <= 0.02f * size; }
int third_word(const std::vector<uint8_t>* const (&b)[5], float (&v)[5]) {  // n-3, n-2, n-1, n, n+1
    size_t least = SIZE_MAX;
    for (const auto* x : b) least = std::min(least, x->size());
    for (size_t k = 0; k + 4 <= least; k += 4) {
        uint32_t w[5];
        for (int j = 0; j < 5; j++) std::memcpy(&w[j], b[j]->data() + k, 4);
        if (w[3] == w[2] || w[3] == w[4]) continue;
        float size = 1e-4f;
        for (int j = 0; j < 5; j++) {
            std::memcpy(&v[j], &w[j], 4);
            const uint32_t e = w[j] >> 23 & 255;
            if ((e < 40 || e == 255) && w[j]) v[j] = float(int32_t(w[j]));
            size = std::max(size, std::fabs(v[j]));
        }
        if (alike(v[0], v[3], size) && alike(v[1], v[2], size) && alike(v[2], v[4], size) && !alike(v[3], v[2], 3 * size)) return int(k / 4);
    }
    return -1;
}

void odd_one(const std::string& what, bool dark, const std::string& example) {
    if (g_odd.size() > 4000 && !g_odd.count(what)) return;
    Odd& o = g_odd[what];
    (dark ? o.dark : o.chance)++;
    if (dark && o.example.empty()) o.example = example;
}

void compare_thirds(uint64_t serial, bool dark) {
    size_t n = 0;
    while (n < g_frames.size() && g_frames[n]->serial != serial) n++;
    if (n < 3 || n + 1 >= g_frames.size() || g_compared >= 400) return;
    if (dark) g_compared++;
    const Frame* f[5];
    for (int j = 0; j < 5; j++) f[j] = g_frames[n - 3 + size_t(j)].get();
    std::map<std::array<int, 5>, bool> done;  // a buffer many draws share counts once
    const auto has = [&](int j, const std::string& key) { return f[j]->keys.count(key) != 0; };
    for (const Drawn& d : f[2]->draws)
        if (!has(3, d.key) && !has(0, d.key) && has(1, d.key) && has(4, d.key)) odd_one("missing: " + d.key, dark, "");
    for (const Drawn& d : f[3]->draws) {
        if (has(0, d.key) && !has(1, d.key) && !has(2, d.key) && !has(4, d.key)) odd_one("only then: " + d.key, dark, "");
        const Drawn* o[5];
        bool all = true;
        for (int j = 0; j < 5 && all; j++) {
            const auto it = f[j]->keys.find(d.key);
            all = it != f[j]->keys.end() && f[j]->draws[size_t(it->second)].inputs.size() == d.inputs.size();
            if (all) o[j] = &f[j]->draws[size_t(it->second)];
        }
        if (!all) continue;
        for (size_t k = 0; k < d.inputs.size(); k++) {
            const Input* in[5];
            for (int j = 0; j < 5; j++) in[j] = &o[j]->inputs[k], all = all && in[j]->name == d.inputs[k].name && (in[j]->blob < 0) == (d.inputs[k].blob < 0);
            if (!all) break;
            char text[240];
            if (in[3]->blob < 0) {
                const auto same = [&](int x, int y) { return in[x]->address == in[y]->address && in[x]->size == in[y]->size; };
                if (same(0, 3) && same(1, 2) && same(2, 4) && !same(2, 3)) {
                    std::snprintf(text, sizeof text, "%llx/%llx, not %llx/%llx", (unsigned long long)in[3]->address, (unsigned long long)in[3]->size,
                                  (unsigned long long)in[2]->address, (unsigned long long)in[2]->size);
                    odd_one(d.key + " " + in[3]->name, dark, text);
                }
                continue;
            }
            char range[64];
            std::snprintf(range, sizeof range, "@%llx+%llx", (unsigned long long)in[3]->address, (unsigned long long)in[3]->size);
            if (!done.emplace(std::array{in[0]->blob, in[1]->blob, in[2]->blob, in[3]->blob, in[4]->blob}, true).second) continue;
            const std::vector<uint8_t>* b[5];
            for (int j = 0; j < 5; j++) b[j] = &f[j]->blobs[size_t(in[j]->blob)];
            float v[5];
            if (const int at = third_word(b, v); at >= 0) {
                std::snprintf(text, sizeof text, "%s: %g, %g, %g, [%g], %g; the frames before at @%llx, @%llx", range, v[0], v[1], v[2], v[3], v[4],
                              (unsigned long long)in[2]->address, (unsigned long long)in[1]->address);
                odd_one(d.key + " " + in[3]->name + " word " + std::to_string(at), dark, text);
            }
        }
    }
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
    if (c.order == INT32_MAX && a.serial && a.w == b.w && b.w == now.w)
        if (const int cells = single_cells(a.cells, b.cells, now.cells, change); cells * 50 >= kCells && change < 0) {
            compare_thirds(b.serial, true);
            compare_thirds(a.serial, false);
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
    std::vector<std::pair<int64_t, const std::string*>> most;
    for (const auto& [what, o] : g_odd)
        if (o.dark >= 2 && o.dark > 2 * o.chance) most.push_back({int64_t(o.dark) - 2 * int64_t(o.chance), &what});
    std::sort(most.begin(), most.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    log("flicker test: thirds: %d dark frames compared with those around them; %zu things unlike in them, the most often first:", g_compared, most.size());
    for (size_t k = 0; k < most.size() && k < 40; k++) {
        const Odd& o = g_odd[*most[k].second];
        log("flicker test:   thirds: %llu dark, %llu by chance: %s %s", (unsigned long long)o.dark, (unsigned long long)o.chance, most[k].second->c_str(), o.example.c_str());
    }
    g_odd.clear(), g_compared = 0;  // each round by itself: only those standing still tell anything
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

int kept_blob(Frame& f, const uint8_t* p, uint64_t address, uint64_t size) {
    const auto [it, made] = f.at.emplace(std::pair{address, size}, int(f.blobs.size()));
    // The same range again: as it is now, when a command wrote it since.
    if (!made && std::memcmp(f.blobs[size_t(it->second)].data(), p, size) == 0) return it->second;
    it->second = int(f.blobs.size());
    f.blobs.emplace_back(p, p + size), f.bytes += size;
    return it->second;
}

// A draw or dispatch with what it reads. `kind` names it from frame to frame, with its number among those of that name.
void keep_drawn(const std::string& kind, std::initializer_list<std::pair<int, const char*>> stages, bool textures) {
    if (g_frames.empty()) return;
    Frame& f = *g_frames.back();
    if (f.serial != g_serial || f.bytes > 12u << 20 || f.draws.size() >= 4000) return;
    Drawn d;
    d.key = kind + "#" + std::to_string(f.seen[kind]++);
    for (const auto& [stage, name] : stages)
        for (int storage = 0; storage < 2; storage++)
            for (int k = 0; k < (storage ? 16 : 18); k++) {
                const replay::Range& r = storage ? g_state.storage[stage][k] : g_state.uniforms[stage][k];
                const uint8_t* p = r.address && r.size ? replay::guest_bytes(r.address) : nullptr;
                if (!p) continue;
                Input in{std::string(name) + (storage ? " storage " : " uniform ") + std::to_string(k), r.address, r.size};
                if (storage && replay::written_overlaps(p, r.size)) continue;  // the GPU's
                in.blob = kept_blob(f, p, r.address, std::min(r.size, storage ? 4 * kBytes : kBytes) & ~3ull);
                d.inputs.push_back(std::move(in));
            }
    if (textures)
        for (size_t k = 0; k < replay::g_textures.resolved.size(); k++) {
            const uint64_t t = replay::g_textures.resolved[k].texture;
            d.inputs.push_back({"texture " + std::to_string(k), t, t ? uint64_t(uintptr_t(image_of(t))) : 0});
        }
    f.keys.emplace(d.key, int(f.draws.size()));
    f.draws.push_back(std::move(d));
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
int flicker_cap() { return now().cap; }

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
    if (g_frames.size() >= 14) g_frames.erase(g_frames.begin());
    g_frames.push_back(std::make_unique<Frame>());
    g_frames.back()->serial = serial;
    Event& e = g_events[serial];
    e.variant = g_variant, e.counted = !g_settle;
}

void flicker_draw(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count) {
    if (!flicker_test_on() || !fs || !t.color_count) return;
    {
        std::lock_guard lk(g_lock);
        char kind[96];
        std::snprintf(kind, sizeof kind, "vs %.8s fs %.8s %llx+%u", vs ? vs->hash.c_str() : "-", fs->hash.c_str(), (unsigned long long)indices, count);
        keep_drawn(kind, {{0, "vs"}, {1, "fs"}}, true);
    }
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
    keep_drawn("cs " + cs->hash.substr(0, 8), {{5, "cs"}}, false);  // its textures are not known yet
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
