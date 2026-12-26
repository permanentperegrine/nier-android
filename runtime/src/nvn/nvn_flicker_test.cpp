// NX_PERF_TEST=3, the launcher's "Flicker test". On a Thor the light under a tent in NieR's desert comes and goes, at some 50 frames
// a second and more, after some walks there (docs/nvn/android-perf/THOR-2612.md). It is not always every third frame, and which
// of the two is right is not known, so this only sorts frames into darker and lighter ones and looks for what goes with that:
// - 18 lines of every presented picture are copied back. Once a part of the screen has gone up and down between two levels
//   several times within 16 frames, the next 16 are kept: every draw and dispatch with its buffers and textures, and the lines of
//   every large picture;
// - a thread of its own then finds the numbers, textures, draws and pictures that are one thing in all darker frames and
//   another in all lighter ones. Some are by chance; what is there in every recording is not;
// - what the light culling and the shadows read is written out for the first recordings, to be compared as lists.
// The game's memory is only read.
#include "nvn_flicker_test.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "nvn_draw_state.h"
#include "nvn_readback.h"
#include "platform.h"

namespace nx::nvn {

using namespace vk;
using replay::g_state;

namespace {

constexpr int kLines = 18, kColumns = 32, kCells = kLines * kColumns;
constexpr size_t kPictures = 20;     // per submit
constexpr uint64_t kBytes = 12288;   // of a buffer
constexpr int kKeep = 16;            // frames kept at a time
constexpr int kRest = 180;           // frames before the next recording
constexpr int kDumped = 2;           // recordings whose light lists are written out
constexpr float kLevel = 5;          // the least between darker and lighter, of 255

using Cells = std::array<float, kCells>;

struct Screen {
    uint64_t serial = 0;
    uint32_t w = 0, h = 0;
    Cells cells{};
};
struct Input {
    std::string name;  // stage and slot
    uint64_t address = 0, size = 0;
    int blob = -1;     // in Frame::blobs; -1: a texture (address: its handle, size: its image) or the GPU's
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
    std::map<std::string, Cells> pictures;
    Cells screen{};
    bool shown = false;  // screen is there
    uint64_t bytes = 0;
};
using Frames = std::vector<std::unique_ptr<Frame>>;

std::mutex& g_lock = *new std::mutex;  // everything below
std::deque<Screen> g_screens;          // the last ones shown
Frames g_frames;                       // the ones kept, oldest first
int g_keep = 0, g_rest = 0;            // frames still to keep, and to wait before the next are
uint64_t g_serial = 0;                 // of the submit being replayed, or the last one

std::mutex& g_found_lock = *new std::mutex;  // the comparing thread's
struct Found {
    int recordings = 0;
    std::string example;
};
std::map<std::string, Found> g_found;
int g_recordings = 0;
std::atomic<bool> g_comparing{false};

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

// ---- darker and lighter ---------------------------------------------------------------------------------------------

// The part of the picture that goes up and down between two levels, and in which frames it is the lighter one.
struct Split {
    std::vector<bool> light;
    std::vector<float> level;  // the part's mean, per frame
    int cells = 0;
    float dark_mean = 0, light_mean = 0;
};
bool split(const std::vector<const Cells*>& f, Split& out) {
    out = {};
    std::vector<int> part;
    for (int k = 0; k < kCells; k++) {
        float lo = 1e9f, hi = -1e9f;
        for (const Cells* c : f) lo = std::min(lo, (*c)[size_t(k)]), hi = std::max(hi, (*c)[size_t(k)]);
        if (hi - lo < kLevel) continue;
        int crossed = 0, near_ends = 0;
        const float middle = (lo + hi) / 2, end = (hi - lo) / 3;
        for (size_t j = 0; j < f.size(); j++) {
            const float v = (*f[j])[size_t(k)];
            near_ends += v < lo + end || v > hi - end;
            crossed += j && (v > middle) != ((*f[j - 1])[size_t(k)] > middle);
        }
        if (crossed >= 4 && near_ends + 2 >= int(f.size())) part.push_back(k);
    }
    out.cells = int(part.size());
    if (out.cells * 50 < kCells) return false;
    float lo = 1e9f, hi = -1e9f;
    for (const Cells* c : f) {
        float sum = 0;
        for (int k : part) sum += (*c)[size_t(k)];
        out.level.push_back(sum / float(part.size()));
        lo = std::min(lo, out.level.back()), hi = std::max(hi, out.level.back());
    }
    // Things that move give levels in between.
    int lights = 0;
    float dark_most = lo, light_least = hi;
    for (float v : out.level) {
        const bool light = v > (lo + hi) / 2;
        out.light.push_back(light), lights += light;
        (light ? out.light_mean : out.dark_mean) += v;
        if (light) light_least = std::min(light_least, v);
        else dark_most = std::max(dark_most, v);
    }
    const int darks = int(f.size()) - lights;
    if (hi - lo < kLevel || lights < 3 || darks < 3) return false;
    out.light_mean /= float(lights), out.dark_mean /= float(darks);
    return light_least - dark_most > (hi - lo) / 3;
}

// ---- what goes with it (a thread of its own) ------------------------------------------------------------------------

float number(uint32_t w) {  // as single_word reads it: a float, or else an integer
    float v;
    std::memcpy(&v, &w, 4);
    const uint32_t e = w >> 23 & 255;
    return (e < 40 || e == 255) && w ? float(int32_t(w)) : v;
}

// Words that are lower in all frames of one kind than in all of the other.
void compare_words(const std::vector<const std::vector<uint8_t>*>& b, const std::vector<bool>& light, const std::string& what,
                   std::map<std::string, std::string>& found) {
    size_t least = SIZE_MAX;
    for (const auto* x : b) least = std::min(least, x->size());
    int logged = 0;
    for (size_t at = 0; at + 4 <= least && logged < 12; at += 4) {
        if (at % 256 == 0 && at + 256 <= least) {  // most do not change at all
            bool same = true;
            for (size_t j = 1; j < b.size() && same; j++) same = std::memcmp(b[j]->data() + at, b[0]->data() + at, 256) == 0;
            if (same) {
                at += 252;
                continue;
            }
        }
        float lo[2] = {INFINITY, INFINITY}, hi[2] = {-INFINITY, -INFINITY};
        for (size_t j = 0; j < b.size(); j++) {
            uint32_t w;
            std::memcpy(&w, b[j]->data() + at, 4);
            const float v = number(w);
            lo[light[j]] = std::min(lo[light[j]], v), hi[light[j]] = std::max(hi[light[j]], v);
        }
        if (!(hi[0] < lo[1] || hi[1] < lo[0])) continue;
        char text[128];
        std::snprintf(text, sizeof text, "darker %g..%g, lighter %g..%g", lo[0], hi[0], lo[1], hi[1]);
        found.emplace(what + " word " + std::to_string(at / 4), text);
        logged++;
    }
}

// A light list and the like: the first frame whole, then the words that changed.
bool written_out(const std::string& key) {
    for (const char* k : {"cs 41da805c#0", "cs a686f644#0", "cs 871b9939#0", "cs e7c25261#0"})
        if (key == k) return true;
    for (const char* k : {"fs 86698c40", "fs e81544bc"})
        if (key.find(k) != std::string::npos && key.ends_with("#0")) return true;
    return false;
}
void write_out(int recording, const Frames& f, uint64_t& budget) {
    std::set<std::vector<int>> done;
    for (const Drawn& d : f[0]->draws) {
        if (!written_out(d.key)) continue;
        for (size_t k = 0; k < d.inputs.size(); k++) {
            std::vector<int> blobs;
            for (const auto& x : f) {
                const auto it = x->keys.find(d.key);
                if (it == x->keys.end()) break;
                const Drawn& o = x->draws[size_t(it->second)];
                if (k >= o.inputs.size() || o.inputs[k].name != d.inputs[k].name || o.inputs[k].blob < 0) break;
                blobs.push_back(o.inputs[k].blob);
            }
            if (blobs.size() != f.size() || !done.insert(blobs).second) continue;
            const std::vector<uint8_t>* before = nullptr;
            for (size_t j = 0; j < f.size(); j++) {
                const std::vector<uint8_t>& now = f[j]->blobs[size_t(blobs[j])];
                std::string line;
                const auto flush = [&] {
                    if (line.empty()) return;
                    log("flicker data %d.%zu %s %s:%s", recording, j, d.key.c_str(), d.inputs[k].name.c_str(), line.c_str());
                    budget -= std::min<uint64_t>(budget, line.size() + 80), line.clear();
                };
                size_t next = SIZE_MAX;
                for (size_t at = 0; at + 4 <= now.size() && budget; at += 4) {
                    uint32_t w, old = 0;
                    std::memcpy(&w, now.data() + at, 4);
                    if (before && at + 4 <= before->size()) std::memcpy(&old, before->data() + at, 4);
                    if (w == old) continue;  // the first frame: nothing where it is 0
                    char text[24];
                    if (at == next && !line.empty()) std::snprintf(text, sizeof text, ",%x", w);
                    else std::snprintf(text, sizeof text, " %zu=%x", at / 4, w);
                    line += text, next = at + 4;
                    if (line.size() > 1700) flush();
                }
                flush();
                before = &now;
            }
        }
    }
}

void compare(Frames f, Split s) {
    std::map<std::string, std::string> found;
    std::string pattern;
    for (size_t j = 0; j < f.size(); j++) {
        char text[32];
        std::snprintf(text, sizeof text, " %s%.0f", s.light[j] ? "+" : "-", s.level[j]);
        pattern += text;
    }
    // Pictures: the same cells do not have to change in each, so each is split by itself.
    std::string pictures;
    for (const auto& [name, first] : f[0]->pictures) {
        std::vector<const Cells*> c;
        for (const auto& x : f)
            if (const auto it = x->pictures.find(name); it != x->pictures.end()) c.push_back(&it->second);
        if (c.size() != f.size()) continue;
        int cells = 0;
        float change = 0;
        for (size_t k = 0; k < size_t(kCells); k++) {
            float lo[2] = {INFINITY, INFINITY}, hi[2] = {-INFINITY, -INFINITY};
            for (size_t j = 0; j < c.size(); j++) lo[s.light[j]] = std::min(lo[s.light[j]], (*c[j])[k]), hi[s.light[j]] = std::max(hi[s.light[j]], (*c[j])[k]);
            const float up = lo[1] - hi[0], down = lo[0] - hi[1];
            if (up > 1) cells++, change += up;
            else if (down > 1) cells++, change -= down;
        }
        char text[160];
        std::snprintf(text, sizeof text, "%s%s: %d cells (%+.0f)", pictures.empty() ? "" : "; ", name.c_str(), cells, cells ? change / float(cells) : 0.0f);
        pictures += text;
    }
    std::map<std::string, std::vector<int>> all;  // draw -> its index in each frame, or -1
    for (size_t j = 0; j < f.size(); j++)
        for (const auto& [key, at] : f[j]->keys) all.try_emplace(key, std::vector<int>(f.size(), -1)).first->second[j] = at;
    std::set<std::vector<int>> done;  // a buffer many draws share counts once
    for (const auto& [key, at] : all) {
        const auto there = [&](bool light) {
            int n = 0, of = 0;
            for (size_t j = 0; j < f.size(); j++)
                if (s.light[j] == light) of++, n += at[j] >= 0;
            return n == of ? 1 : n ? 0 : -1;  // in all, some, none
        };
        const int l = there(true), d = there(false);
        if (l * d == -1) found.emplace("drawn only when " + std::string(l > 0 ? "lighter: " : "darker: ") + key, "");
        if (l != 1 || d != 1) continue;
        const auto drawn = [&](size_t j) -> const Drawn& { return f[j]->draws[size_t(at[j])]; };
        const Drawn& a = drawn(0);
        bool same = true;
        for (size_t j = 1; j < f.size() && same; j++) same = drawn(j).inputs.size() == a.inputs.size();
        for (size_t k = 0; k < a.inputs.size() && same; k++) {
            std::vector<int> blobs;
            std::vector<const std::vector<uint8_t>*> bytes;
            std::set<std::pair<uint64_t, uint64_t>> textures[2];
            for (size_t j = 0; j < f.size(); j++) {
                const Input& in = drawn(j).inputs[k];
                if (in.name != a.inputs[k].name) break;
                if (in.blob >= 0) blobs.push_back(in.blob), bytes.push_back(&f[j]->blobs[size_t(in.blob)]);
                else textures[s.light[j]].insert({in.address, in.size});
            }
            if (bytes.size() == f.size()) {
                if (done.insert(blobs).second) compare_words(bytes, s.light, key + " " + a.inputs[k].name, found);
            } else if (bytes.empty() && !textures[0].empty() && !textures[1].empty()) {
                bool apart = textures[0].size() + textures[1].size() <= 4;
                for (const auto& t : textures[0]) apart = apart && !textures[1].count(t);
                char text[96];
                std::snprintf(text, sizeof text, "darker %llx, lighter %llx", (unsigned long long)textures[0].begin()->first, (unsigned long long)textures[1].begin()->first);
                if (apart) found.emplace(key + " " + a.inputs[k].name, text);
            }
        }
    }
    std::lock_guard lk(g_found_lock);
    const int n = ++g_recordings;
    log("flicker test: recording %d: %d cells between %.0f and %.0f:%s", n, s.cells, s.dark_mean, s.light_mean, pattern.c_str());
    log("flicker test: recording %d: pictures that go with it: %s", n, pictures.c_str());
    for (const auto& [what, example] : found) {
        if (g_found.size() > 20000 && !g_found.count(what)) continue;
        Found& x = g_found[what];
        x.recordings++;
        x.example = example;
    }
    std::vector<std::pair<int, const std::string*>> most;
    for (const auto& [what, x] : g_found) most.push_back({x.recordings, &what});
    std::stable_sort(most.begin(), most.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    log("flicker test: %zu things go with it in this recording, %zu in any; the most often in %d:", found.size(), most.size(), n);
    for (size_t k = 0; k < most.size() && k < 50; k++)
        log("flicker test:   %d of %d: %s: %s", most[k].first, n, most[k].second->c_str(), g_found[*most[k].second].example.c_str());
    if (n <= kDumped) {
        uint64_t budget = 700'000;
        write_out(n, f, budget);
        log("flicker data %d: %s", n, budget ? "all" : "cut off");
    }
}

// ---- under g_lock ----

// The frames kept, once all of them were shown.
void compare_kept() {
    if (g_keep || int(g_frames.size()) < kKeep) return;
    std::vector<const Cells*> c;
    for (const auto& f : g_frames)
        if (f->shown) c.push_back(&f->screen);
    if (int(c.size()) < kKeep) {
        if (g_rest < kRest - 30) g_frames.clear();  // one of them never came
        return;
    }
    Split s;
    if (!split(c, s)) {
        g_frames.clear();  // it had stopped, or the camera moved
        g_rest = std::min(g_rest, 20);
        return;
    }
    if (g_comparing.exchange(true)) return g_frames.clear();
    std::thread([f = std::move(g_frames), s]() mutable {
        compare(std::move(f), std::move(s));
        g_comparing = false;
    }).detach();
    g_frames.clear();
}

void picture_seen(const Copy& c) {
    Cells now{};
    const auto* p = reinterpret_cast<const uint8_t*>(c.r.texels);
    std::array<uint32_t, kCells> n{};
    const uint32_t width = uint32_t(c.r.width);
    for (int y = 0; y < kLines; y++)
        for (uint32_t x = 0; x < width; x += 4) {
            const size_t cell = size_t(y) * kColumns + size_t(x) * kColumns / width;
            now[cell] += texel(p + (size_t(y) * width + x) * c.bytes, c.format), n[cell]++;
        }
    for (size_t k = 0; k < size_t(kCells); k++) now[k] /= float(std::max(1u, n[k]));
    const bool screen = c.order == INT32_MAX;
    for (const auto& f : g_frames)
        if (f->serial == c.of) {
            if (screen) f->screen = now, f->shown = true;
            else f->pictures[c.name] = now;
        }
    if (!screen) return;
    if (!g_screens.empty() && (g_screens.back().w != c.w || g_screens.back().h != c.h)) g_screens.clear();
    g_screens.push_back({c.of, c.w, c.h, now});
    if (g_screens.size() > size_t(kKeep)) g_screens.pop_front();
    if (g_screens.size() < size_t(kKeep) || g_keep || g_rest || !g_frames.empty() || g_comparing) return;
    std::vector<const Cells*> last;
    for (const Screen& s : g_screens) last.push_back(&s.cells);
    Split s;
    if (split(last, s)) g_keep = kKeep, g_rest = kKeep + kRest;
}

void collect() {
    for (;;) {  // oldest first
        Copy* next = nullptr;
        for (auto& c : g_copies)
            if (readback_done(c->r) && (!next || c->of < next->of || (c->of == next->of && c->order < next->order))) next = c.get();
        if (!next) break;
        picture_seen(*next);
        next->r.busy = false;
    }
    compare_kept();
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
                if (storage && replay::written_overlaps(p, r.size)) {  // the GPU's: its bytes are not here
                    in.size = 0, in.address = 0, in.name += " (the GPU's)";
                    d.inputs.push_back(std::move(in));
                    continue;
                }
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

}  // namespace

bool flicker_test_on() {
    static const bool on = std::getenv("NX_PERF_TEST") && std::getenv("NX_PERF_TEST")[0] == '3';
    return on;
}
void flicker_begin_submit(uint64_t serial) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    collect();
    if (g_rest) g_rest--;
    g_serial = serial, g_targets.clear(), g_order = 0;
    if (g_keep) {
        g_keep--;
        g_frames.push_back(std::make_unique<Frame>());
        g_frames.back()->serial = serial;
    }
}

void flicker_draw(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count) {
    if (!flicker_test_on() || !fs || !t.color_count) return;
    std::lock_guard lk(g_lock);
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
    keep_drawn("cs " + cs->hash.substr(0, 8), {{5, "cs"}}, false);  // its textures are not known yet
}

void flicker_end_submit(VkCommandBuffer cb) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    // The scene alternates between two textures, so a picture goes by its size, format and place among those alike.
    std::map<std::string, int> same;
    for (const Target& t : g_targets) {
        if (GpuImage* img = image_of(t.texture)) {
            char text[96];
            std::snprintf(text, sizeof text, "%ux%u f%d colour %d", t.w, t.h, int(img->format), t.at);
            const std::string name = text;
            copy_lines(cb, *img, name + ("#" + std::to_string(++same[name])), t.order, t.w, t.h);
        }
    }
}

void flicker_present(VkCommandBuffer cb, GpuImage& shown) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    copy_lines(cb, shown, "the screen", INT32_MAX, shown.width, shown.height);
}

}  // namespace nx::nvn
