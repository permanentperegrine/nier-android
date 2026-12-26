// NX_PERF_TEST=3, the launcher's "Flicker test". On a Thor the soft light under a tent in NieR's desert is missing in every
// third frame, but only after some walks there (docs/nvn/android-perf/THOR-2612.md): with every setting of the replay, and first in
// the scene's own picture. The game keeps what an object's draw reads three times, 256 bytes apart, and uses them in turn; this
// looks for one of the three that is out of date. The player stands still where it flickers:
// - 18 lines of every presented picture are copied back. When the screen was dark at frame n, unlike n-1 and n+1, and three
//   frames before too, every draw and dispatch of the next 12 frames is kept with its buffers and textures (nothing is kept
//   otherwise: the first version did it always and slowed the game so much that it did not flicker);
// - what is alike in frames n and n-3 but not in n-1, n-2 and n+1 (which are alike) is counted, with a frame that is not
//   dark in n's place as well, to tell chance from cause;
// - numbers that are odd in that way to the last bit, in the same place every time, are then put right in the game's
//   memory just before the draw, for 5 s of every 10. If it flickers in the other 5 s only, that is the cause.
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

#include "nvn_copy_threads.h"
#include "nvn_draw_state.h"
#include "nvn_readback.h"
#include "platform.h"

namespace nx::nvn {

using namespace vk;
using replay::g_state;

namespace {

constexpr const char* kVariants[] = {"as it is", "with the odd numbers put right"};
constexpr int kVariantCount = int(std::size(kVariants));
constexpr uint64_t kStep = 5'000'000'000ull;
constexpr int kSettle = 30;  // frames left out after a change
constexpr int kLines = 18, kColumns = 32, kCells = kLines * kColumns;
constexpr size_t kPictures = 20;     // per submit
constexpr uint64_t kBytes = 12288;   // of a buffer
constexpr int kKeep = 12;               // frames kept at a time
constexpr int kRest = 90;               // frames between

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
struct Event {
    int variant = 0;
    bool counted = false;
    bool shown = false;     // the presented picture was different
};

std::mutex& g_lock = *new std::mutex;  // everything below
std::map<uint64_t, Event> g_events;    // by the submit's serial
std::map<std::string, PictureTrack> g_pictures;
struct Sum {
    uint64_t frames = 0, shown = 0;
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
int g_keep = 0, g_rest = 0;  // frames still to keep, and to wait before the next are
uint64_t g_last_dark = 0;
int g_in_step = 0;  // dark frames three after the one before, in a row
std::map<std::string, uint64_t> g_stage;  // the first picture that is dark in the frames kept
struct Repair {
    uint32_t word, odd, right;
    uint64_t seen, tried = 0;  // tried: times written
};
std::map<uint64_t, std::vector<Repair>> g_repairs;  // guest address of the buffer -> its numbers

uint64_t g_serial = 0;  // of the submit being replayed, or the last one

// The submit's targets, in the order of the last draw into each.
struct Target {
    uint64_t texture;
    std::string fs;
    int at = 0;  // colour target
    uint32_t w = 0, h = 0;
    int order = 0;
};
std::vector<Target> g_targets;
int g_order = 0;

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

// ---- under g_lock ----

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

// The numbers that are odd to the last bit, to be put right.
void note_repairs(uint64_t address, const std::vector<uint8_t>* const (&b)[5]) {
    size_t least = SIZE_MAX;
    for (const auto* x : b) least = std::min(least, x->size());
    if (least > 1024) return;  // an object's own buffers are 256 and 512 bytes
    for (uint32_t k = 0; 4 * k + 4 <= least; k++) {
        uint32_t w[5];
        for (int j = 0; j < 5; j++) std::memcpy(&w[j], b[j]->data() + 4 * k, 4);
        if (w[0] != w[3] || w[1] != w[2] || w[2] != w[4] || w[3] == w[2]) continue;
        auto& all = g_repairs[address];
        const auto it = std::find_if(all.begin(), all.end(), [&](const Repair& r) { return r.word == k; });
        if (it == all.end()) all.push_back({k, w[3], w[2], 1});
        else if (it->odd == w[3] && it->right == w[2]) it->seen++;
        else *it = {k, w[3], w[2], 1};
    }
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
            if (dark) note_repairs(in[3]->address, b);
            if (const int at = third_word(b, v); at >= 0) {
                std::snprintf(text, sizeof text, "%s: %g, %g, %g, [%g], %g; the frames before at @%llx, @%llx", range, v[0], v[1], v[2], v[3], v[4],
                              (unsigned long long)in[2]->address, (unsigned long long)in[1]->address);
                odd_one(d.key + " " + in[3]->name + " word " + std::to_string(at), dark, text);
            }
        }
    }
}

uint64_t frames_apart(uint64_t from, uint64_t to) {  // submits between two serials; 99: one is not known any more
    const auto a = g_events.find(from), b = g_events.find(to);
    return a == g_events.end() || b == g_events.end() ? 99 : uint64_t(std::distance(a, b));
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
    if (c.order == INT32_MAX && a.serial && a.w == b.w && b.w == now.w)
        if (const int cells = single_cells(a.cells, b.cells, now.cells, change); cells * 50 >= kCells && change < 0) {
            if (auto e = g_events.find(b.serial); e != g_events.end()) e->second.shown = true;
            const uint64_t apart = g_last_dark ? frames_apart(g_last_dark, b.serial) : 0;
            g_in_step = apart == 3 ? g_in_step + 1 : 0, g_last_dark = b.serial;
            if (g_in_step >= 2 && !g_keep && !g_rest && g_variant == 0) g_keep = kKeep, g_rest = kKeep + kRest, g_frames.clear();
            compare_thirds(b.serial, true);
            compare_thirds(a.serial, false);
        }
    if (c.order != INT32_MAX && a.serial && a.w == b.w && b.w == now.w && single_cells(a.cells, b.cells, now.cells, change) * 50 >= kCells && change < 0)
        g_stage[c.name]++;
    t.last[0] = t.last[1], t.last[1] = now;
}

void report() {
    const auto percent = [](const Sum& s) { return s.frames ? 100.0 * double(s.shown) / double(s.frames) : 0.0; };
    size_t words = 0;
    uint64_t written = 0;
    for (const auto& [address, all] : g_repairs)
        for (const Repair& r : all) words += r.seen >= 2, written += r.tried;
    log("flicker test: dark in single frames: %llu of %llu frames (%.0f%%) %s, %llu of %llu (%.0f%%) %s (%zu of them, written %llu times)",
        (unsigned long long)g_sums[0].shown, (unsigned long long)g_sums[0].frames, percent(g_sums[0]), kVariants[0],
        (unsigned long long)g_sums[1].shown, (unsigned long long)g_sums[1].frames, percent(g_sums[1]), kVariants[1], words, (unsigned long long)written);
    if (g_compared) {
        std::string stages;
        for (const auto& [name, n] : g_stage) stages += (stages.empty() ? "" : ", ") + name + " x" + std::to_string(n);
        log("flicker test: pictures dark in the frames kept: %s", stages.c_str());
        std::vector<std::pair<int64_t, const std::string*>> most;
        for (const auto& [what, o] : g_odd)
            if (o.dark >= 2 && o.dark > 2 * o.chance) most.push_back({int64_t(o.dark) - 2 * int64_t(o.chance), &what});
        std::sort(most.begin(), most.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
        log("flicker test: thirds: %d dark frames compared with those around them; %zu things unlike in them, the most often first:", g_compared, most.size());
        for (size_t k = 0; k < most.size() && k < 60; k++) {
            const Odd& o = g_odd[*most[k].second];
            log("flicker test:   thirds: %llu dark, %llu by chance: %s %s", (unsigned long long)o.dark, (unsigned long long)o.chance, most[k].second->c_str(), o.example.c_str());
        }
    }
    // Each report by itself: only those standing still tell anything. The repairs stay.
    g_odd.clear(), g_stage.clear(), g_compared = 0;
    for (Sum& s : g_sums) s = {};
}

// Submits old enough that everything about them has arrived.
void settle_events() {
    while (g_events.size() > 24) {
        const Event e = g_events.begin()->second;
        g_events.erase(g_events.begin());
        if (e.counted) g_sums[e.variant].frames++, g_sums[e.variant].shown += e.shown;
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

// The odd numbers of what this draw is about to read, put right in the game's memory.
void put_right(int stage) {
    for (int k = 0; k < 34; k++) {
        const replay::Range& r = k < 18 ? g_state.uniforms[stage][k] : g_state.storage[stage][k - 18];
        const auto it = r.address ? g_repairs.find(r.address) : g_repairs.end();
        if (it == g_repairs.end()) continue;
        uint8_t* p = const_cast<uint8_t*>(replay::guest_bytes(r.address));
        for (Repair& w : it->second) {
            uint32_t now = 0;
            if (!p || w.seen < 2 || 4 * uint64_t(w.word) + 4 > r.size) continue;
            std::memcpy(&now, p + 4 * w.word, 4);
            if (now != w.odd) continue;
            copy_before_write(p + 4 * w.word, 4);
            std::memcpy(p + 4 * w.word, &w.right, 4);
            replay::dedup_invalidate(p + 4 * w.word, 4);
            w.tried++;
        }
    }
}

}  // namespace

bool flicker_test_on() {
    static const bool on = std::getenv("NX_PERF_TEST") && std::getenv("NX_PERF_TEST")[0] == '3';
    return on;
}
void flicker_begin_submit(uint64_t serial) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    collect();
    const uint64_t t = plat::monotonic_ns();
    if (!g_step_from) g_step_from = t;
    static int steps = 0;
    if (t - g_step_from >= kStep) {
        g_step_from = t, g_settle = kSettle;
        g_variant = (g_variant + 1) % kVariantCount;
        if (++steps % (2 * kVariantCount) == 0) report();
    }
    if (g_settle) g_settle--;
    if (g_rest && --g_rest == kRest - 30) g_frames.clear();  // all of them have been compared
    g_serial = serial, g_targets.clear(), g_order = 0;
    if (g_keep) {
        g_keep--;
        g_frames.push_back(std::make_unique<Frame>());
        g_frames.back()->serial = serial;
    }
    Event& e = g_events[serial];
    e.variant = g_variant, e.counted = !g_settle;
}

void flicker_draw(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count) {
    if (!flicker_test_on() || !fs || !t.color_count) return;
    std::lock_guard lk(g_lock);
    if (g_variant == 1 && !g_repairs.empty()) put_right(0), put_right(1);
    if (g_frames.empty() || g_frames.back()->serial != g_serial) return;
    {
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
        it->w = w, it->h = h;
        if (it->fs == fs->hash) continue;
        it->fs = fs->hash;
    }
}

void flicker_dispatch(const ShaderInfo* cs) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    if (g_variant == 1 && !g_repairs.empty()) put_right(5);
    keep_drawn("cs " + cs->hash.substr(0, 8), {{5, "cs"}}, false);  // its textures are not known yet
}

void flicker_end_submit(VkCommandBuffer cb) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    for (const Target& t : g_targets) {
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

}  // namespace nx::nvn
