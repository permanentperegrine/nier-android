// NX_PERF_TEST=3, the launcher's "Flicker test". On a Thor the light under a tent in NieR's desert comes and goes, at some 50 frames
// a second and more, after some walks there (docs/nvn/android-perf/THOR-2612.md). It is not always every third frame, and which
// of the two is right is not known, so this only sorts frames into darker and lighter ones and looks for what goes with that:
// - 18 lines of every presented picture are copied back. Once a part of the screen has gone up and down between two levels
//   several times within 16 frames, the next 16 are kept: every draw and dispatch with its buffers and textures, and the lines of
//   every large picture;
// - a thread of its own then finds the numbers, textures, draws and pictures that are one thing in all darker frames and
//   another in all lighter ones. Some are by chance; what is there in every recording is not;
// - the scene's picture is also copied before some of its draws. The first copy that goes with the light says between which
//   two draws it comes in, and the next recording looks closer there, until one draw is left. That one is logged with its
//   shaders, and the recordings after it copy the pictures it reads;
// - on a Thor many draws had it at once, and nothing the game hands over went with it. So the pictures the scene and the
//   full-screen passes before it read are copied as they are when they are first read, the shadow maps among them, and compared channel by
//   channel; the numbers bound as uniforms are copied back from the GPU, compared and held against the game's memory; and
//   for some pixels that flicker the log has every picture's value in all frames ("flicker values") and the list of lights of that
//   tile (made by cs a686f644), together with the shaders of the passes that drew what the scene reads.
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
#include "nvn_live_settings.h"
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
constexpr int kRest = 60;            // frames before the next recording
constexpr size_t kSnaps = 24;        // copies of the scene within one frame
constexpr int kMost = 20;             // recordings per session: the log's last 3 MB are to hold them all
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
    const ShaderInfo *vs = nullptr, *fs = nullptr, *cs = nullptr;
    bool scene = false;  // into the scene's lit picture
};
// The lines of a picture as they are, and a uniform's bytes on the GPU (in raw "bound").
struct Lines {
    uint32_t w = 0, h = 0, bytes = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    std::vector<uint8_t> data;
};
struct Bound {
    std::string key, name;  // the draw's, the input's
    uint32_t at = 0, size = 0;
};
struct Frame {
    uint64_t serial = 0;
    std::vector<Drawn> draws;
    std::map<std::string, int> keys;  // key -> index in draws
    std::map<std::string, int> seen;  // how many of a kind so far
    std::map<std::pair<uint64_t, uint64_t>, int> at;  // guest range -> blob, until it is written again
    std::vector<std::vector<uint8_t>> blobs;
    std::map<std::string, Cells> pictures;
    std::map<std::string, Lines> lines;               // the pictures without those before a draw
    std::map<std::string, std::vector<uint8_t>> raw;  // "tiles", "bound": as they are
    std::vector<Bound> bound;
    std::vector<std::string> texels;                  // the CPU's writes into images with layers
    size_t texel_writes = 0;                          // all of them
    std::map<std::string, std::string> made_by;       // a picture that is read -> the draw it is from
    Cells screen{};
    bool shown = false;  // screen is there
    uint32_t w = 0, h = 0;  // the scene's
    uint64_t bytes = 0;
};
using Frames = std::vector<std::unique_ptr<Frame>>;

std::mutex& g_lock = *new std::mutex;  // everything below
std::deque<Screen> g_screens;          // the last ones shown
Frames g_frames;                       // the ones kept, oldest first
int g_keep = 0, g_rest = 0;            // frames still to keep, and to wait before the next are; the first one kept only says which
                                       // draws there are
std::vector<std::string> g_snaps;      // the draws before which the scene is copied, in order
std::string g_after, g_before;         // the light comes in with one of the draws from the first to before the second; empty: any
std::string g_guilty;                  // the one draw
uint64_t g_serial = 0;                 // of the submit being replayed, or the last one

std::mutex& g_found_lock = *new std::mutex;  // the comparing thread's
struct Found {
    int recordings = 0;
    std::string example;
};
std::map<std::string, Found> g_found;
std::atomic<int> g_recordings{0};
std::atomic<bool> g_comparing{false};
bool g_restarted = false;  // under g_lock: the test was switched, and has not begun anew yet
uint64_t g_from = 0;       // the first submit since then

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
std::string g_snap;  // the draw flicker_snap_wanted said yes to

struct Copy {
    Readback r;
    uint64_t of = 0;  // the submit it belongs to
    int order = 0;
    uint32_t w = 0, h = 0, bytes = 4;
    VkFormat format = VK_FORMAT_UNDEFINED;
    std::string name;
    bool raw = false;
};
std::vector<std::unique_ptr<Copy>> g_copies;

// Of this submit:
replay::Range g_tiles;
std::vector<uint64_t> g_reads, g_new_reads;     // pictures copied when first read; those of the draw at hand
std::map<uint64_t, std::string> g_makers;       // a texture -> the last draw into it
std::map<std::string, int> g_read_names;
bool g_scene_seen = false;
constexpr size_t kReads = 24;
struct BoundRange {
    VkBuffer buffer;
    uint64_t offset;
    uint32_t at, size;
};
std::vector<BoundRange> g_bound;
std::vector<Bound> g_bound_names;
uint32_t g_bound_bytes = 0;
std::string g_bound_key;                        // the draw whose uniforms are kept; empty: none
constexpr uint32_t kBoundMost = 2u << 20;

uint32_t texel_bytes(VkFormat f) {
    switch (f) {
        case VK_FORMAT_R8_UNORM: return 1;
        case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_B8G8R8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_SRGB: case VK_FORMAT_A2B10G10R10_UNORM_PACK32: case VK_FORMAT_B10G11R11_UFLOAT_PACK32: return 4;
        case VK_FORMAT_D32_SFLOAT: case VK_FORMAT_D32_SFLOAT_S8_UINT: case VK_FORMAT_R32_SFLOAT: return 4;  // the depth alone
        case VK_FORMAT_D16_UNORM: case VK_FORMAT_D16_UNORM_S8_UINT: return 2;
        case VK_FORMAT_X8_D24_UNORM_PACK32: case VK_FORMAT_D24_UNORM_S8_UINT: return 4;
        case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
        default: return 0;  // not followed
    }
}

std::array<float, 4> channels(const uint8_t* p, VkFormat f, int* count);
// A texel as 0..255. Light has no upper end: the dark half of the scale is for what is under 0.1.
float small_float(uint32_t bits, int mantissa) {
    const uint32_t e = bits >> mantissa & 31, m = bits & ((1u << mantissa) - 1);
    const float v = e ? std::ldexp(1.0f + float(m) / float(1u << mantissa), int(e) - 15) : std::ldexp(float(m) / float(1u << mantissa), -14);
    return 255.0f * v / (v + 0.1f);
}
float texel(const uint8_t* p, VkFormat f) {
    if (f == VK_FORMAT_R8_UNORM) return p[0];
    if (f == VK_FORMAT_R32_SFLOAT || f == VK_FORMAT_D16_UNORM || f == VK_FORMAT_D16_UNORM_S8_UINT || f == VK_FORMAT_X8_D24_UNORM_PACK32 || f == VK_FORMAT_D24_UNORM_S8_UINT) {
        int n;
        return 255.0f * channels(p, f, &n)[0];
    }
    if (f == VK_FORMAT_R16G16B16A16_SFLOAT) {
        uint16_t v[3];
        std::memcpy(v, p, 6);
        return (small_float(v[0] & 0x7fff, 10) + small_float(v[1] & 0x7fff, 10) + small_float(v[2] & 0x7fff, 10)) / 3;
    }
    if (f == VK_FORMAT_D32_SFLOAT || f == VK_FORMAT_D32_SFLOAT_S8_UINT) {
        float v;
        std::memcpy(&v, p, 4);
        return 255.0f * v;
    }
    uint32_t v;
    std::memcpy(&v, p, 4);
    if (f == VK_FORMAT_B10G11R11_UFLOAT_PACK32)
        return (small_float(v & 0x7ff, 6) + small_float(v >> 11 & 0x7ff, 6) + small_float(v >> 22, 5)) / 3;
    if (f == VK_FORMAT_A2B10G10R10_UNORM_PACK32) return float((v & 1023) + (v >> 10 & 1023) + (v >> 20 & 1023)) / 12;
    return float((v & 255) + (v >> 8 & 255) + (v >> 16 & 255)) / 3;
}

// A texel's channels, 0..1 or as far as light goes.
std::array<float, 4> channels(const uint8_t* p, VkFormat f, int* count) {
    std::array<float, 4> out{};
    const auto half = [](uint32_t v) { return (v & 0x8000 ? -1.0f : 1.0f) * ((v >> 10 & 31) ? std::ldexp(1.0f + float(v & 1023) / 1024.0f, int(v >> 10 & 31) - 15) : std::ldexp(float(v & 1023) / 1024.0f, -14)); };
    const auto small = [](uint32_t v, int m) { return (v >> m) ? std::ldexp(1.0f + float(v & ((1u << m) - 1)) / float(1u << m), int(v >> m) - 15) : std::ldexp(float(v & ((1u << m) - 1)) / float(1u << m), -14); };
    uint32_t v = 0;
    std::memcpy(&v, p, std::min(4u, texel_bytes(f)));
    *count = 1;
    switch (f) {
        case VK_FORMAT_R8_UNORM: out[0] = float(v & 255) / 255; break;
        case VK_FORMAT_D16_UNORM: case VK_FORMAT_D16_UNORM_S8_UINT: out[0] = float(v & 65535) / 65535; break;
        case VK_FORMAT_X8_D24_UNORM_PACK32: case VK_FORMAT_D24_UNORM_S8_UINT: out[0] = float(v & 0xffffff) / float(0xffffff); break;
        case VK_FORMAT_D32_SFLOAT: case VK_FORMAT_D32_SFLOAT_S8_UINT: case VK_FORMAT_R32_SFLOAT: std::memcpy(&out[0], p, 4); break;
        case VK_FORMAT_B10G11R11_UFLOAT_PACK32: *count = 3, out = {small(v & 2047, 6), small(v >> 11 & 2047, 6), small(v >> 22, 5), 0}; break;
        case VK_FORMAT_A2B10G10R10_UNORM_PACK32: *count = 4, out = {float(v & 1023) / 1023, float(v >> 10 & 1023) / 1023, float(v >> 20 & 1023) / 1023, float(v >> 30) / 3}; break;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            *count = 4;
            for (size_t k = 0; k < 4; k++) {
                uint16_t h;
                std::memcpy(&h, p + 2 * k, 2);
                out[k] = half(h);
            }
            break;
        default:
            *count = 4;
            for (size_t k = 0; k < 4; k++) out[k] = float(v >> 8 * k & 255) / 255;
    }
    return out;
}

// ---- darker and lighter ---------------------------------------------------------------------------------------------

// The part of the picture that goes up and down between two levels, and in which frames it is the lighter one.
struct Split {
    std::vector<bool> light;
    std::vector<float> level;  // the part's mean, per frame
    std::array<bool, kCells> in{};  // the part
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
        if (crossed >= 4 && near_ends + 2 >= int(f.size())) part.push_back(k), out.in[size_t(k)] = true;
    }
    out.cells = int(part.size());
    if (out.cells < 5) return false;  // small patches of grass flicker as well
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
    // The part as a whole goes up and down. While the player walks past leaves each cell does by itself: build 59 recorded that.
    int crossed = 0;
    for (size_t j = 1; j < out.light.size(); j++) crossed += out.light[j] != out.light[j - 1];
    if (crossed < 4) return false;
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

// How many cells are darker in all frames of one kind than in all of the other; `within`: only of the part that flickers.
int apart(const std::vector<const Cells*>& c, const Split& s, float* change, bool within) {
    int cells = 0;
    float sum = 0;
    for (size_t k = 0; k < size_t(kCells); k++) {
        if (within && !s.in[k]) continue;
        float lo[2] = {INFINITY, INFINITY}, hi[2] = {-INFINITY, -INFINITY};
        for (size_t j = 0; j < c.size(); j++) lo[s.light[j]] = std::min(lo[s.light[j]], (*c[j])[k]), hi[s.light[j]] = std::max(hi[s.light[j]], (*c[j])[k]);
        const float up = lo[1] - hi[0], down = lo[0] - hi[1];
        if (up > 1) cells++, sum += up;
        else if (down > 1) cells++, sum -= down;
    }
    if (change) *change = cells ? sum / float(cells) : 0;
    return cells;
}

// A shader's code and constants, to be read elsewhere.
void write_shader(const char* what, const ShaderInfo* s) {
    static const char* kDigits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto write = [&](const char* part, const uint8_t* p, size_t size) {
        std::string line;
        for (size_t k = 0; k < size; k += 3) {
            const uint32_t v = uint32_t(p[k]) << 16 | uint32_t(k + 1 < size ? p[k + 1] : 0) << 8 | (k + 2 < size ? p[k + 2] : 0);
            for (int j = 3; j >= 0; j--) line += kDigits[v >> 6 * j & 63];
            if (line.size() >= 1800 || k + 3 >= size) log("flicker shader %s %.16s %s %zu: %s", what, s->hash.c_str(), part, size, line.c_str()), line.clear();
        }
    };
    static std::set<std::string> written;  // one thread at a time
    if (!s || s->spirv.size() > 150'000 || written.size() >= 14 || !written.insert(s->hash).second) return;
    write("code", reinterpret_cast<const uint8_t*>(s->spirv.data()), s->spirv.size() * 4);
    write("constants", s->constants.data(), s->constants.size());
}

// Where the light comes in, from the copies of the scene.
void search(const Frames& f, const Split& s, const std::vector<std::string>& snaps) {
    std::vector<int> cells(snaps.size(), -1);  // -1: not there in every frame
    std::string counts;
    for (size_t k = 0; k < snaps.size(); k++) {
        std::vector<const Cells*> c;
        for (const auto& x : f)
            if (const auto it = x->pictures.find("before " + snaps[k]); it != x->pictures.end()) c.push_back(&it->second);
        if (c.size() == f.size()) cells[k] = apart(c, s, nullptr, true);
        counts += " " + std::to_string(cells[k]);
    }
    log("flicker test: search: of %d cells, those that go with it before each of %zu draws:%s", s.cells, snaps.size(), counts.c_str());
    size_t from = snaps.size();  // the first copy from which on all have it
    int known = 0;
    for (size_t k = snaps.size(); k-- > 0;) {
        if (cells[k] < 0) continue;
        known++;
        if (cells[k] * 4 < s.cells) break;
        from = k;
    }
    if (!known) return;
    std::string after, before;
    for (size_t k = 0; k < from; k++)
        if (cells[k] >= 0) after = snaps[k];
    if (from < snaps.size()) before = snaps[from];
    // How many draws are left, by the first frame.
    int left = 0;
    bool in = after.empty();
    const Drawn* first = nullptr;
    for (const Drawn& d : f[0]->draws) {
        if (!d.scene) continue;
        if (d.key == after) in = true;
        if (d.key == before) break;
        if (in && !left++) first = &d;
    }
    log("flicker test: search: it comes in from %s to before %s, %d draws", after.empty() ? "the start" : after.c_str(), before.empty() ? "the end" : before.c_str(), left);
    std::lock_guard lk(g_lock);
    if (left != 1 || !first) {
        g_after = after, g_before = before;
        return;
    }
    g_after.clear(), g_before.clear();  // from the start again: another place may have another
    if (g_guilty == first->key) return;
    g_guilty = first->key;
    log("flicker test: search: found %s", first->key.c_str());
    for (const Input& i : first->inputs)
        log("flicker test: search:   %s %s %llx+%llx", i.name.c_str(), i.blob >= 0 ? "numbers" : "", (unsigned long long)i.address, (unsigned long long)i.size);
    write_shader("vs", first->vs), write_shader("fs", first->fs);
}

// A buffer in every frame: whole in the first, then what is new in each.
void write_blobs(int n, const std::string& name, const std::vector<const std::vector<uint8_t>*>& b) {
    std::vector<uint32_t> last;
    for (size_t j = 0; j < b.size(); j++) {
        std::vector<uint32_t> now(b[j]->size() / 4);
        std::memcpy(now.data(), b[j]->data(), now.size() * 4);
        last.resize(now.size());
        std::string line;
        const auto flush = [&] {
            if (!line.empty()) log("flicker light %d.%zu %s:%s", n, j, name.c_str(), line.c_str()), line.clear();
        };
        bool run = false;
        for (size_t k = 0; k < now.size(); k++) {
            if (now[k] == last[k]) {
                run = false;
                continue;
            }
            char text[40];
            if (run) std::snprintf(text, sizeof text, ",%x", now[k]);
            else std::snprintf(text, sizeof text, " %zu=%x", k, now[k]);
            line += text, run = true;
            if (line.size() > 900) flush(), run = false;
        }
        flush();
        last = std::move(now);
    }
}

// The uniforms' bytes from the GPU as inputs of their draws, each kind of shader once. Which differ from the game's memory.
std::string add_bound(const Frames& f) {
    std::map<std::string, int> other;  // -> frames
    for (const auto& x : f) {
        const auto raw = x->raw.find("bound");
        if (raw == x->raw.end()) continue;
        std::map<std::pair<uint32_t, uint32_t>, int> blobs;
        std::set<std::string> differ;
        for (const Bound& b : x->bound) {
            const auto at = x->keys.find(b.key);
            if (at == x->keys.end() || size_t(b.at) + b.size > raw->second.size()) continue;
            const auto [blob, made] = blobs.emplace(std::pair{b.at, b.size}, int(x->blobs.size()));
            if (made) x->blobs.emplace_back(raw->second.begin() + b.at, raw->second.begin() + b.at + b.size);
            Drawn& d = x->draws[size_t(at->second)];
            Input in{b.name + " on the GPU", 0, b.size, blob->second};
            for (const Input& i : d.inputs) {
                if (i.name != b.name || i.blob < 0) continue;
                const auto &there = x->blobs[size_t(i.blob)], &here = x->blobs[size_t(in.blob)];
                for (size_t k = 0; k + 4 <= std::min(there.size(), here.size()); k += 4)
                    if (std::memcmp(&there[k], &here[k], 4)) {
                        differ.insert(d.key.substr(0, 23) + " " + b.name + " word " + std::to_string(k / 4));
                        break;
                    }
                break;
            }
            d.inputs.push_back(std::move(in));
        }
        for (const std::string& name : differ) other[name]++;
    }
    std::string out;
    int n = 0;
    for (const auto& [name, frames] : other)
        if (n++ < 12) out += (out.empty() ? "" : "; ") + name + " in " + std::to_string(frames) + " of " + std::to_string(f.size());
    if (n > 12) out += "; " + std::to_string(n - 12) + " more";
    return out;
}

// The pictures' channels by themselves: texels that are lower in all frames of one kind than in all of the other.
std::string channels_with(const Frames& f, const Split& s) {
    std::string out;
    for (const auto& [name, first] : f[0]->lines) {
        std::vector<const Lines*> l;
        for (const auto& x : f)
            if (const auto it = x->lines.find(name); it != x->lines.end() && it->second.w == first.w && it->second.format == first.format) l.push_back(&it->second);
        if (l.size() != f.size() || !first.w) continue;
        int count = 1, with[4] = {}, texels = 0;
        for (size_t at = 0; at + first.bytes <= first.data.size(); at += size_t(first.bytes) * 4, texels++) {
            float lo[2][4], hi[2][4];
            for (int g = 0; g < 2; g++) std::fill(lo[g], lo[g] + 4, INFINITY), std::fill(hi[g], hi[g] + 4, -INFINITY);
            for (size_t j = 0; j < l.size(); j++) {
                const auto v = channels(l[j]->data.data() + at, first.format, &count);
                for (size_t k = 0; k < 4; k++) lo[s.light[j]][k] = std::min(lo[s.light[j]][k], v[k]), hi[s.light[j]][k] = std::max(hi[s.light[j]][k], v[k]);
            }
            for (size_t k = 0; k < 4; k++) with[k] += hi[0][k] < lo[1][k] || hi[1][k] < lo[0][k];
        }
        char text[160];
        int n = std::snprintf(text, sizeof text, "%s%s: ", out.empty() ? "" : "; ", name.c_str());
        for (int k = 0; k < count && n < int(sizeof text) - 16; k++) n += std::snprintf(text + n, sizeof text - size_t(n), "%s%d", k ? "/" : "", with[k]);
        out += text;
        out += " of " + std::to_string(texels);
    }
    return out;
}

// Some pixels that flicker: every picture's value there and the tile's lights, in each frame.
void light(const Frames& f, const Split& s, int n) {
    const Lines* scene = nullptr;
    std::string scene_name;
    for (const auto& [name, l] : f[0]->lines)  // the scene's last picture
        if (l.format == VK_FORMAT_B10G11R11_UFLOAT_PACK32 && !name.starts_with("read") && l.w == f[0]->w) {
            int cells = 0;
            std::vector<const Cells*> c;
            for (const auto& x : f)
                if (const auto it = x->pictures.find(name); it != x->pictures.end()) c.push_back(&it->second);
            if (c.size() == f.size()) cells = apart(c, s, nullptr, true);
            if (cells) scene = &l, scene_name = name;
        }
    if (!scene) return log("flicker values %d: no picture of the scene goes with it", n);
    // The texels that differ most, not two in one cell.
    std::map<int, std::pair<float, size_t>> best;  // cell -> how far apart, texel
    for (size_t t = 0; t < size_t(scene->w) * kLines; t++) {
        const int cell = int(t / scene->w) * kColumns + int(t % scene->w * kColumns / scene->w);
        if (!s.in[size_t(cell)]) continue;
        float lo[2] = {INFINITY, INFINITY}, hi[2] = {-INFINITY, -INFINITY};
        for (size_t j = 0; j < f.size(); j++) {
            const auto it = f[j]->lines.find(scene_name);
            if (it == f[j]->lines.end() || it->second.w != scene->w) return log("flicker values %d: the scene's size changed", n);
            const float v = texel(it->second.data.data() + t * scene->bytes, scene->format);
            lo[s.light[j]] = std::min(lo[s.light[j]], v), hi[s.light[j]] = std::max(hi[s.light[j]], v);
        }
        auto& b = best[cell];
        if (lo[1] - hi[0] > b.first) b = {lo[1] - hi[0], t};
    }
    std::vector<std::pair<float, size_t>> texels;
    for (const auto& [cell, b] : best)
        if (b.first > 3) texels.push_back(b);
    std::sort(texels.rbegin(), texels.rend());
    if (texels.size() > 5) texels.resize(5);
    for (const auto& [by, t] : texels) {
        const uint32_t x = uint32_t(t % scene->w), line = uint32_t(t / scene->w), y = (2 * line + 1) * scene->h / (2 * kLines);
        log("flicker values %d: pixel %u, %u of %ux%u (%s, %.0f apart)", n, x, y, scene->w, scene->h, scene_name.c_str(), by);
        for (const auto& [name, first] : f[0]->lines) {
            if (!first.w || uint64_t(first.w) * scene->h / std::max(1u, first.h) * 50 / scene->w != 50) continue;  // a shadow map: other places
            std::string text;
            for (size_t j = 0; j < f.size(); j++) {
                const auto it = f[j]->lines.find(name);
                text += s.light[j] ? " +" : " -";
                if (it == f[j]->lines.end() || !it->second.w) continue;
                const Lines& l = it->second;
                int count = 1;
                const auto v = channels(l.data.data() + (size_t(line) * l.w + size_t(x) * l.w / scene->w) * l.bytes, l.format, &count);
                for (int k = 0; k < count; k++) {
                    char one[24];
                    std::snprintf(one, sizeof one, "%s%.3g", k ? "/" : "", v[size_t(k)]);
                    text += one;
                }
            }
            log("flicker values %d:   %s:%s", n, name.c_str(), text.c_str());
        }
        for (size_t j = 0; j < f.size(); j++) {
            const auto raw = f[j]->raw.find("tiles");
            uint32_t lights = 0, spots = 0;
            for (const Drawn& d : f[j]->draws)
                if (d.scene)
                    for (const Input& i : d.inputs)
                        if (i.name == "fs uniform 11" && i.blob >= 0 && f[j]->blobs[size_t(i.blob)].size() >= 0x1000)
                            std::memcpy(&lights, f[j]->blobs[size_t(i.blob)].data(), 4), std::memcpy(&spots, f[j]->blobs[size_t(i.blob)].data() + 4, 4);
            if (raw == f[j]->raw.end() || lights > 64 || spots > 64) continue;
            // Tiles of 32x32 pixels, as many as the scene's size takes, each with a number per light and an end; after all of them
            // the same for the spot lights.
            const size_t row = (scene->w + 31) / 32, tiles = row * ((scene->h + 31) / 32), tile = size_t(y / 32) * row + x / 32;
            std::string text;
            const auto words = [&](size_t at, size_t count) {
                for (size_t k = at; k < at + count && (k + 1) * 4 <= raw->second.size(); k++) {
                    uint32_t v;
                    std::memcpy(&v, &raw->second[k * 4], 4);
                    char one[16];
                    std::snprintf(one, sizeof one, " %x", v);
                    text += one;
                }
            };
            words(tile * (lights + 2), lights + 2), text += " |", words(tiles * (lights + 2) + tile * (spots + 1), spots + 4);
            log("flicker values %d:   %c%zu: %u lights, %u spots, the tile's:%s", n, s.light[j] ? '+' : '-', j, lights, spots, text.c_str());
        }
    }
    // Who drew what the scene reads: shaders, and what those read.
    static std::set<std::string> told;
    for (const auto& [name, key] : f[0]->made_by) {
        const auto at = f[0]->keys.find(key);
        if (at == f[0]->keys.end()) continue;
        const Drawn& d = f[0]->draws[size_t(at->second)];
        std::string reads;
        for (const Input& i : d.inputs)
            if (i.blob < 0 && i.address) reads += " " + i.name.substr(i.name.find(' ') + 1) + "=" + [&] {
                char t[24];
                std::snprintf(t, sizeof t, "%llx", (unsigned long long)i.address);
                return std::string(t);
            }();
        log("flicker values %d: %s is from %s; its textures:%s", n, name.c_str(), key.c_str(), reads.c_str());
        if (d.vs && d.fs && told.size() < 8 && told.insert(d.fs->hash).second) {
            write_shader("vs", d.vs), write_shader("fs", d.fs);
            for (const Input& i : d.inputs) {
                if (i.blob < 0 || !i.name.starts_with("fs uniform") || i.name.ends_with("GPU")) continue;
                std::vector<const std::vector<uint8_t>*> b;
                for (const auto& x : f) {
                    const auto there = x->keys.find(d.key);
                    if (there == x->keys.end()) break;
                    for (const Input& o : x->draws[size_t(there->second)].inputs)
                        if (o.name == i.name && o.blob >= 0) b.push_back(&x->blobs[size_t(o.blob)]);
                }
                if (b.size() == f.size()) write_blobs(n, d.key + " " + i.name, b);
            }
        }
    }
}

void compare(Frames f, Split s, std::vector<std::string> snaps) {
    const std::string other = add_bound(f);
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
        if (name.starts_with("before ")) continue;  // search
        std::vector<const Cells*> c;
        for (const auto& x : f)
            if (const auto it = x->pictures.find(name); it != x->pictures.end()) c.push_back(&it->second);
        if (c.size() != f.size()) continue;
        float change = 0;
        const int cells = apart(c, s, &change, false);
        char text[160];
        std::snprintf(text, sizeof text, "%s%s: %d cells (%+.0f)", pictures.empty() ? "" : "; ", name.c_str(), cells, change);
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
    std::unique_lock lk(g_found_lock);
    const int n = ++g_recordings;
    log("flicker test: recording %d: %d cells between %.0f and %.0f:%s", n, s.cells, s.dark_mean, s.light_mean, pattern.c_str());
    log("flicker test: recording %d: pictures that go with it: %s", n, pictures.c_str());
    for (size_t j = 0; j < f.size(); j++) {
        std::string all;
        for (const std::string& t : f[j]->texels) all += " " + t;
        log("flicker texels %d: %c%zu: %zu writes;%s", n, s.light[j] ? '+' : '-', j, f[j]->texel_writes, all.c_str());
    }
    if (!other.empty()) log("flicker test: recording %d: the GPU had other numbers than the game's memory: %s", n, other.c_str());
    log("flicker test: recording %d: channels that go with it: %s", n, channels_with(f, s).c_str());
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
    for (size_t k = 0; k < most.size() && k < 30; k++)
        log("flicker test:   %d of %d: %s: %s", most[k].first, n, most[k].second->c_str(), g_found[*most[k].second].example.c_str());
    lk.unlock();
    search(f, s, snaps);
    light(f, s, n);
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
        g_rest = std::min(g_rest, 5);
        return;
    }
    if (g_recordings >= kMost || g_comparing.exchange(true)) return g_frames.clear();
    std::thread([f = std::move(g_frames), s, snaps = g_snaps]() mutable {
        compare(std::move(f), std::move(s), std::move(snaps));
        g_comparing = false;
    }).detach();
    g_frames.clear();
}

void picture_seen(const Copy& c) {
    if (c.of < g_from) return;
    if (c.raw) {
        const auto* p = reinterpret_cast<const uint8_t*>(c.r.texels);
        for (const auto& f : g_frames)
            if (f->serial == c.of) f->raw[c.name].assign(p, p + c.bytes);
        return;
    }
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
            else {
                f->pictures[c.name] = now;
                if (!c.name.starts_with("before ")) f->lines[c.name] = {c.r.width > 0 ? uint32_t(c.r.width) : 0, c.h, c.bytes, c.format, std::vector<uint8_t>(p, p + size_t(c.r.width) * kLines * c.bytes)};
            }
        }
    if (!screen) return;
    if (!g_screens.empty() && (g_screens.back().w != c.w || g_screens.back().h != c.h)) g_screens.clear();
    g_screens.push_back({c.of, c.w, c.h, now});
    if (g_screens.size() > size_t(kKeep)) g_screens.pop_front();
    if (g_screens.size() < size_t(kKeep) || g_keep || g_rest || !g_frames.empty() || g_comparing || g_recordings >= kMost) return;
    std::vector<const Cells*> last;
    for (const Screen& s : g_screens) last.push_back(&s.cells);
    Split s;
    if (split(last, s)) g_keep = kKeep + 1, g_rest = kKeep + 1 + kRest, g_snaps.clear();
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

Copy* free_copy(uint64_t size) {
    Copy* c = nullptr;
    for (auto& k : g_copies)
        if (!k->r.busy && (!c || (c->r.size < size && k->r.size >= size))) c = k.get();
    if (!c || (c->r.size && c->r.size < size && g_copies.size() < kPictures)) {
        if (g_copies.size() >= 8 * (kPictures + kSnaps + kReads + 4)) return nullptr;  // the GPU is far behind
        g_copies.push_back(std::make_unique<Copy>()), c = g_copies.back().get();
    }
    if (c->r.size < size && !readback_make(c->r, size)) return nullptr;
    c->raw = false;
    return c;
}
void to_cpu(VkCommandBuffer cb, Copy& c) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
    c.r.busy = true, c.r.serial = frame_recording_serial(), c.of = g_serial;
}
// The light lists and the uniforms, as the GPU has them at the end of the submit.
void copy_light(VkCommandBuffer cb) {
    const auto raw = [&](const char* name, uint64_t size) -> Copy* {
        Copy* c = free_copy(size);
        if (c) c->raw = true, c->order = 0, c->name = name, c->bytes = uint32_t(size);
        return c;
    };
    if (g_bound_bytes) {
        if (Copy* c = raw("bound", g_bound_bytes)) {
            for (const BoundRange& b : g_bound) {
                const VkBufferCopy r{b.offset, b.at, b.size};
                p_vkCmdCopyBuffer(cb, b.buffer, c->r.buffer, 1, &r);
            }
            to_cpu(cb, *c);
            g_frames.back()->bound = std::move(g_bound_names), g_bound_names.clear();
        }
    }
    const uint8_t* p = g_tiles.address ? replay::guest_bytes(g_tiles.address) : nullptr;
    const uint64_t size = std::min<uint64_t>(g_tiles.size & ~3ull, 1u << 20);
    Upload u;
    if (!p || !size || !replay::written_read(cb, p, size, size, 16, u)) return;
    if (Copy* c = raw("tiles", size)) {
        const VkBufferCopy r{u.offset, 0, size};
        p_vkCmdCopyBuffer(cb, u.buffer, c->r.buffer, 1, &r);
        to_cpu(cb, *c);
    }
}

void copy_lines(VkCommandBuffer cb, GpuImage& img, const std::string& name, int order, uint32_t w, uint32_t h, uint32_t layer = 0) {
    const uint32_t bytes = texel_bytes(img.format);
    if (!bytes || !img.image || img.layout == VK_IMAGE_LAYOUT_UNDEFINED || w > img.width || h > img.height || h < uint32_t(kLines)) return;
    Copy* c = free_copy(std::max<uint64_t>(uint64_t(img.width) * kLines * bytes, 2048ull * kLines * 4));
    if (!c) return;
    const VkImageLayout back = img.layout;
    transition(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy lines[kLines]{};
    for (int y = 0; y < kLines; y++) {
        lines[y].bufferOffset = uint64_t(y) * w * bytes;
        lines[y].imageSubresource = {img.aspect == VK_IMAGE_ASPECT_COLOR_BIT ? VK_IMAGE_ASPECT_COLOR_BIT : VK_IMAGE_ASPECT_DEPTH_BIT, 0, layer, 1};
        lines[y].imageOffset = {0, int32_t((2 * uint32_t(y) + 1) * h / (2 * kLines)), 0};
        lines[y].imageExtent = {w, 1, 1};
    }
    p_vkCmdCopyImageToBuffer(cb, img.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, c->r.buffer, kLines, lines);
    transition(cb, img, back);
    to_cpu(cb, *c);
    c->r.width = int(w), c->r.height = kLines;
    c->order = order, c->w = w, c->h = h, c->bytes = bytes, c->format = img.format, c->name = name;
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
Drawn* keep_drawn(const std::string& kind, std::initializer_list<std::pair<int, const char*>> stages, bool textures) {
    if (g_frames.empty()) return nullptr;
    Frame& f = *g_frames.back();
    if (f.serial != g_serial || f.bytes > 12u << 20 || f.draws.size() >= 4000) return nullptr;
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
    return &f.draws.back();
}

std::string kind_of(const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count) {
    char kind[96];
    std::snprintf(kind, sizeof kind, "vs %.8s fs %.8s %llx+%u", vs ? vs->hash.c_str() : "-", fs->hash.c_str(), (unsigned long long)indices, count);
    return kind;
}
// A draw into the lit scene: an HDR picture with depth, larger than the effects'.
bool into_scene(const Targets& t) {
    if (!t.color_count || !t.colors[0] || !t.depth || !g_state.has_viewport || g_state.viewport[0] || g_state.viewport[1]) return false;
    const GpuImage* img = image_of(t.colors[0]);
    return img && img->format == VK_FORMAT_B10G11R11_UFLOAT_PACK32 && g_state.viewport[2] >= 600 && g_state.viewport[2] > g_state.viewport[3];
}

// One that covers its picture: a rectangle, or a triangle.
bool fullscreen(uint32_t count) { return count <= 6; }

// After the first frame: before which draws the scene is copied in the next ones.
void choose_snaps() {
    std::vector<std::string> all;
    for (const Drawn& d : g_frames.back()->draws)
        if (d.scene) all.push_back(d.key);
    auto from = g_after.empty() ? all.begin() : std::find(all.begin(), all.end(), g_after);
    auto to = g_before.empty() ? all.end() : std::find(all.begin(), all.end(), g_before);
    if (to != all.end()) ++to;
    else if (!g_before.empty()) from = all.end();  // gone
    if (from >= to) from = all.begin(), to = all.end(), g_after.clear(), g_before.clear();
    const size_t n = size_t(to - from), want = std::min(n, kSnaps);
    g_snaps.clear();
    for (size_t k = 0; k < want; k++) g_snaps.push_back(from[std::ptrdiff_t(want < 2 ? 0 : k * (n - 1) / (want - 1))]);
    g_frames.clear();
}

}  // namespace

bool flicker_test_on() {
    return live(Live::Test) == 3;
}
// The copies stay: the GPU may still write into them. What they hold is not looked at (g_from).
static void forget() {
    g_screens.clear(), g_frames.clear(), g_snaps.clear();
    g_keep = g_rest = 0;
    g_after.clear(), g_before.clear(), g_guilty.clear();
}
void flicker_restart() {
    std::lock_guard lk(g_lock);
    forget();
    g_restarted = true;
}
void flicker_begin_submit(uint64_t serial) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    if (g_restarted && !g_comparing) {  // a comparison still at work counts with those before
        forget();  // that comparison may have left where to look next
        g_restarted = false, g_from = serial, g_recordings = 0;
        std::lock_guard found(g_found_lock);
        g_found.clear();
        log("flicker test: ready, up to %d recordings", kMost);
    }
    if (g_restarted) {
        g_serial = serial, g_targets.clear();
        return;
    }
    collect();
    if (g_rest) g_rest--;
    g_serial = serial, g_targets.clear(), g_order = 0, g_tiles = {};
    g_reads.clear(), g_new_reads.clear(), g_makers.clear(), g_read_names.clear(), g_scene_seen = false;
    g_bound.clear(), g_bound_names.clear(), g_bound_bytes = 0, g_bound_key.clear();
    if (g_keep) {
        g_keep--;
        g_frames.push_back(std::make_unique<Frame>());
        g_frames.back()->serial = serial;
    }
}

void flicker_draw(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count) {
    if (!flicker_test_on() || !fs || !t.color_count) return;
    std::lock_guard lk(g_lock);
    g_bound_key.clear();
    if (g_frames.empty() || g_frames.back()->serial != g_serial) return;
    if (Drawn* d = keep_drawn(kind_of(vs, fs, indices, count), {{0, "vs"}, {1, "fs"}}, true)) {
        d->vs = vs, d->fs = fs, d->scene = into_scene(t);
        if (d->scene) g_frames.back()->w = uint32_t(g_state.viewport[2]), g_frames.back()->h = uint32_t(g_state.viewport[3]);
        if (d->scene || fullscreen(count)) g_bound_key = d->key;
        g_scene_seen |= d->scene;
        for (uint32_t k = 0; k < std::min(t.color_count, 4u); k++)
            if (t.colors[k]) g_makers[t.colors[k]] = d->key;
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

bool flicker_snap_wanted(const Targets& t, const ShaderInfo* vs, const ShaderInfo* fs, uint64_t indices, uint32_t count) {
    if (!flicker_test_on() || !fs) return false;
    std::lock_guard lk(g_lock);
    g_new_reads.clear();
    if (g_snaps.empty() || g_frames.empty() || g_frames.back()->serial != g_serial) return false;
    const bool scene = into_scene(t);
    if (scene || (fullscreen(count) && !g_scene_seen))
        for (const auto& r : replay::g_textures.resolved) {
            const GpuImage* img = r.texture ? image_of(r.texture) : nullptr;
            if (!img || !img->rendered || img->width < 64 || g_reads.size() >= kReads) continue;
            if (std::find(g_reads.begin(), g_reads.end(), r.texture) == g_reads.end()) g_reads.push_back(r.texture), g_new_reads.push_back(r.texture);
        }
    if (!scene) return !g_new_reads.empty();
    const std::string kind = kind_of(vs, fs, indices, count);
    const auto& seen = g_frames.back()->seen;
    const auto it = seen.find(kind);
    g_snap = kind + "#" + std::to_string(it == seen.end() ? 0 : it->second);
    return !g_new_reads.empty() || std::find(g_snaps.begin(), g_snaps.end(), g_snap) != g_snaps.end();
}
void flicker_snap(VkCommandBuffer cb, const Targets& t) {
    std::lock_guard lk(g_lock);
    const uint32_t w = uint32_t(g_state.viewport[2]), h = uint32_t(g_state.viewport[3]);
    if (GpuImage* img = image_of(t.colors[0]); img && into_scene(t) && std::find(g_snaps.begin(), g_snaps.end(), g_snap) != g_snaps.end())
        copy_lines(cb, *img, "before " + g_snap, 0, w, h);
    for (uint64_t texture : g_new_reads) {
        GpuImage* img = image_of(texture);
        if (!img || !texel_bytes(img->format)) continue;
        // A picture drawn in a part of its image: at the scene's scale where it has the scene's size, and half of that.
        const GpuImage* to = t.colors[0] ? image_of(t.colors[0]) : nullptr;
        uint32_t iw = img->width, ih = img->height;
        if (to && iw == to->width && ih == to->height) iw = w, ih = h;
        else if (to && iw * 2 == to->width && ih * 2 == to->height) iw = w / 2, ih = h / 2;
        char text[96];
        std::snprintf(text, sizeof text, "read: f%d %ux%u", int(img->format), img->width, img->height);
        std::string name = text;
        name += "#" + std::to_string(++g_read_names[name]);
        if (const auto made = g_makers.find(texture); made != g_makers.end()) g_frames.back()->made_by[name] = made->second;
        for (uint32_t layer = 0; layer < std::min(img->layers, 4u); layer++) copy_lines(cb, *img, layer ? name + " layer " + std::to_string(layer) : name, 0, iw, ih, layer);
    }
}

void flicker_bound(int stage, int slot, const Upload& u, uint64_t size) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    if (g_bound_key.empty() || !u.buffer || !size || g_bound_names.size() >= 20000) return;
    const uint32_t n = uint32_t(std::min(size, kBytes) & ~3ull);
    auto it = std::find_if(g_bound.rbegin(), g_bound.rend(), [&](const BoundRange& b) { return b.buffer == u.buffer && b.offset == u.offset && b.size >= n; });
    if (it == g_bound.rend()) {
        if (!n || g_bound_bytes + n > kBoundMost) return;
        g_bound.push_back({u.buffer, u.offset, g_bound_bytes, n}), g_bound_bytes += n;
        it = g_bound.rbegin();
    }
    g_bound_names.push_back({g_bound_key, std::string(stage ? "fs" : "vs") + " uniform " + std::to_string(slot), it->at, n});
}

void flicker_texels(const GpuImage& img, const Texture::TexelWrite& w) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    if (g_frames.empty() || g_frames.back()->serial != g_serial) return;
    Frame& f = *g_frames.back();
    f.texel_writes++;
    // Light probes: a face's last level is one texel, its light from that side.
    if (img.layers < 6 || w.level + 1 != img.levels || f.texels.size() >= 60) return;
    int count = 0;
    const uint32_t bytes = texel_bytes(img.format);
    if (!bytes || w.data.size() < bytes) return;
    const auto v = channels(w.data.data(), img.format, &count);
    char text[80];
    std::snprintf(text, sizeof text, "%ux%u z%u view%u %.3g/%.3g/%.3g", img.width, img.height, w.z, w.view_layer, v[0], v[1], v[2]);
    f.texels.push_back(text);
}

void flicker_dispatch(const ShaderInfo* cs) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    if (Drawn* d = keep_drawn("cs " + cs->hash.substr(0, 8), {{5, "cs"}}, false)) d->cs = cs;  // its textures are not known yet
    if (cs->hash.starts_with("a686f644")) g_tiles = g_state.storage[5][0];
}

void flicker_end_submit(VkCommandBuffer cb) {
    if (!flicker_test_on()) return;
    std::lock_guard lk(g_lock);
    // The scene alternates between two textures, so a picture goes by its format and place among those alike (its
    // size changes with the load).
    std::map<std::string, int> same;
    if (!g_frames.empty() && g_frames.back()->serial == g_serial && g_keep == kKeep) return choose_snaps();
    if (!g_frames.empty() && g_frames.back()->serial == g_serial) copy_light(cb);
    for (const Target& t : g_targets) {
        if (GpuImage* img = image_of(t.texture)) {
            char text[96];
            std::snprintf(text, sizeof text, "f%d colour %d", int(img->format), t.at);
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
