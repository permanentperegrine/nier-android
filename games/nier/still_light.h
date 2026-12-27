// NieR's indirect light (Enlighten 3, solved on the CPU by three threads) while nothing changes it. In every update the
// solver goes through all it knows of each part of the level to find out how much the light changed, and leaves the
// part alone when that is below a threshold: standing still, that search was two thirds of those threads' time and
// solved nothing in 20 seconds (THOR-2612.md, build 91). Here are its two halves without the search, for lighting.cpp:
// only where the outcome is certain, bit for bit. No dependency on the runtime: tests/still_light_test.cpp.
#pragma once

#include <cstdint>
#include <cstring>
#include <mutex>
#include <unordered_map>

#if defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace nier::light {

template <typename T>
T at(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v);
    return v;
}

// The light that falls on a part of the level, as the solver reads it: a header, then values of four halves or floats, whose
// fourth is the change; the one before the last holds the change of the whole.
constexpr uint32_t kInputHeader = 0x20, kMostInput = 1u << 20;
inline uint32_t input_bytes(uint64_t input) { return at<uint32_t>(input + 0x14); }

// ---- a part that is not solved in this update: its changes are added up for later ----

// What each input changed by, into v. False: a layout the solver's code should see itself.
inline bool changes(const uint64_t* inputs, int count, float* v) {
    for (int k = 0; k < count; k++) {
        v[k] = 0;
        const uint64_t p = inputs[k];
        if (!p || at<uint32_t>(p + 0x18) != 0) continue;
        const uint32_t format = at<uint32_t>(p + 0x1c), bytes = input_bytes(p);
        if (format > 1 || bytes < kInputHeader || bytes > kMostInput) return false;
        const uint32_t stride = format ? 8 : 16, n = (bytes - kInputHeader) / stride;
        if (n < 2) return false;
        const uint64_t last = p + kInputHeader + uint64_t(n - 2) * stride;
        if (!format) {
            v[k] = at<float>(last + 12);
        } else {
#if defined(__aarch64__)
            v[k] = vgetq_lane_f32(vcvt_f32_f16(vreinterpret_f16_u16(vld1_u16(reinterpret_cast<const uint16_t*>(last)))), 3);
#else
            if (at<uint16_t>(last + 6) & 0x7fff) return false;  // the test's machine: zeros only
#endif
        }
    }
    return true;
}
inline bool all_zero(const float* v, int count) {
    for (int k = 0; k < count; k++)
        if (!(v[k] == 0)) return false;
    return true;
}

// Of the level's fixed data: `block` weights the inputs for that block of the part.
inline const uint16_t* weights(uint64_t part, int block) {
    const uint64_t e = part + 0x20 + uint64_t(block) * 0x20;
    const uint64_t n = at<uint16_t>(e + 8), m = at<uint16_t>(e + 12);
    const uint64_t a = (e + uint64_t(int64_t(at<int32_t>(e + 16))) + n * 2 + 3) & ~3ull;
    return reinterpret_cast<const uint16_t*>(a + n * 4 + m * 2);
}

// sum[b] += (the changes weighted for block b) / kWhole, in the order and with the rounding of the solver's loop, which does
// one weight of one block at a time.
constexpr float kWhole = 14745375.0f;  // 65535 * 225
inline void add_changes(uint64_t part, int blocks, const float* v, int count, float* sum) {
#pragma clang fp contract(off)
    int b = 0;
#if defined(__aarch64__)
    for (; b + 4 <= blocks; b += 4) {
        const uint16_t* w[4] = {weights(part, b), weights(part, b + 1), weights(part, b + 2), weights(part, b + 3)};
        float32x4_t s = vdupq_n_f32(0);
        int k = 0;
        for (; k + 4 <= count; k += 4) {
            const uint16x4x2_t x = vzip_u16(vld1_u16(w[0] + k), vld1_u16(w[2] + k)), y = vzip_u16(vld1_u16(w[1] + k), vld1_u16(w[3] + k));
            const uint16x4x2_t lo = vzip_u16(x.val[0], y.val[0]), hi = vzip_u16(x.val[1], y.val[1]);
            const uint16x4_t column[4] = {lo.val[0], lo.val[1], hi.val[0], hi.val[1]};
            for (int j = 0; j < 4; j++) {
                const float32x4_t t = vmulq_n_f32(vcvtq_f32_u32(vmovl_u16(column[j])), v[k + j]);
                s = vaddq_f32(s, t);
            }
        }
        for (; k < count; k++) {
            const float f[4] = {float(w[0][k]), float(w[1][k]), float(w[2][k]), float(w[3][k])};
            const float32x4_t t = vmulq_n_f32(vld1q_f32(f), v[k]);
            s = vaddq_f32(s, t);
        }
        const float32x4_t d = vdivq_f32(s, vdupq_n_f32(kWhole));
        vst1q_f32(sum + b, vaddq_f32(d, vld1q_f32(sum + b)));
    }
#endif
    for (; b < blocks; b++) {
        const uint16_t* w = weights(part, b);
        float s = 0;
        for (int k = 0; k < count; k++) {
            const float t = v[k] * float(w[k]);
            s = s + t;
        }
        const float d = s / kWhole;
        sum[b] = d + sum[b];
    }
}

// ---- a part that is due: solved only where enough changed ----

inline uint64_t mix(uint64_t h, uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ h >> 29;
}
// With the processor's AES rounds where it has them (the phone): one per 16 bytes, each a one to one change of its lane, so a
// single difference always stays one. Most of what a part costs while its light stands still is this reading.
inline uint64_t digest(uint64_t p, uint64_t size) {
    uint64_t r = size, k = 0;
#if defined(__aarch64__) && defined(__ARM_FEATURE_AES)
    if (size >= 64) {
        uint8x16_t h[4] = {vdupq_n_u8(0x9e), vdupq_n_u8(0x37), vdupq_n_u8(0x79), vdupq_n_u8(0xb9)};
        for (; k + 64 <= size; k += 64) {
            const uint8x16x4_t v = vld1q_u8_x4(reinterpret_cast<const uint8_t*>(p + k));
            for (int l = 0; l < 4; l++) h[l] = vaesmcq_u8(vaeseq_u8(h[l], v.val[l]));
        }
        for (int l = 0; l < 4; l++) {
            const uint64x2_t w = vreinterpretq_u64_u8(h[l]);
            r = mix(mix(r, vgetq_lane_u64(w, 0)), vgetq_lane_u64(w, 1));
        }
    }
#else
    uint64_t h[4] = {0x9E3779B97F4A7C15ull, 1, 2, 3};
    for (; k + 32 <= size; k += 32)
        for (int l = 0; l < 4; l++) h[l] = (h[l] ^ at<uint64_t>(p + k + 8 * l)) * 0x100000001B3ull + (h[l] >> 29);
    for (uint64_t x : h) r = mix(r, x);
#endif
    for (; k + 8 <= size; k += 8) r = mix(r, at<uint64_t>(p + k));
    for (; k + 4 <= size; k += 4) r = mix(r, at<uint32_t>(p + k));
    return r;
}

// Everything the solver decides by, whether it solves anything: the task's settings, the light on each input, and what it
// noted per block (`noted`: floats, then two words). 0: a layout not known, or one with more pictures than the one form that
// was looked at.
inline uint64_t decided_by(uint64_t task, uint64_t part, const uint64_t* inputs) {
    if (at<uint64_t>(task + 0x50) && at<uint64_t>(task + 0x58)) return 0;  // another function
    const int blocks = at<int32_t>(part + 8), count = at<int32_t>(part + 12);
    const uint64_t noted = at<uint64_t>(task + 0x60);
    if (!noted || blocks <= 0 || blocks > 1 << 16 || count <= 0 || count > 1 << 14) return 0;
    uint64_t h = mix(at<uint64_t>(task), part);
    h = mix(h, digest(task + 0x24, 0x18));  // formats, scales, strides, the threshold and what the light is multiplied by
    h = mix(h, at<uint32_t>(task + 0x3c));
    h = mix(h, digest(task + 0x40, 0x28));  // the pictures and `noted`
    h = mix(h, at<uint8_t>(task + 0x68));
    h = mix(h, digest(part, 0x40));
    for (int k = 0; k < count; k++) {
        const uint64_t p = inputs[k];
        if (!p) {
            h = mix(h, 0);
            continue;
        }
        const uint32_t bytes = input_bytes(p);
        if (bytes < kInputHeader || bytes > kMostInput) return 0;
        h = mix(h, digest(p, bytes));
    }
    h = mix(h, digest(noted, uint64_t(blocks) * 4 + 8));
    if (const uint64_t picture = at<uint64_t>(task + 0x48)) {  // read again where nothing is solved, and its seams copied
        const uint32_t stride = at<uint32_t>(task + 0x34), wide = at<uint16_t>(part + 0x10), high = at<uint16_t>(part + 0x12);
        if (stride < wide || stride > 1 << 14) return 0;
        for (uint32_t y = 0; y < high; y++) h = mix(h, digest(picture + uint64_t(y) * stride * 4, uint64_t(wide) * 4));
    }
    return h ? h : 1;
}

// The parts whose last solve did nothing at all, and by what it was decided: with the same again it would do nothing again.
class Still {
public:
    // Before a solve. False: not worth asking (the part's light changes in every update): one solve in 8 is.
    bool ask(uint64_t part) {
        std::lock_guard lk(lock_);
        Part& p = parts_[part];
        return p.changing < 4 || ++p.passed % 8 == 0;
    }
    bool same(uint64_t part, uint64_t decided) {
        std::lock_guard lk(lock_);
        const auto it = parts_.find(part);
        return it != parts_.end() && it->second.decided == decided;
    }
    // After one: `after` is what the next would be decided by.
    void solved(uint64_t part, uint64_t before, uint64_t after, bool nothing) {
        std::lock_guard lk(lock_);
        if (parts_.size() > 1 << 14) parts_.clear();
        Part& p = parts_[part];
        const bool still = nothing && before == after;
        p.decided = still ? after : 0;
        p.changing = still ? 0 : p.changing + 1;
    }

private:
    struct Part {
        uint64_t decided = 0;
        uint32_t changing = 0, passed = 0;
    };
    std::mutex lock_;
    std::unordered_map<uint64_t, Part> parts_;
};

}  // namespace nier::light
