// Compute results back to guest memory in one pass (NX_LEAN_RESULTS, nvn_written.cpp). No dependency on the runtime:
// tests/lean_results_test.cpp.
#pragma once

#include <cstdint>
#include <cstring>

namespace nx::nvn {

// The words (4 bytes) of `from` that differ from `was` go to `to`, and to `expect` unless that is null. Afterwards `was`
// holds all of `from`. Returns the 8-byte words with a difference.
inline uint64_t apply_results(const uint8_t* from, uint8_t* was, uint8_t* to, uint8_t* expect, uint64_t size) {
    uint64_t changed = 0, k = 0;
    const auto put = [&](uint64_t at, uint64_t n) {
        std::memcpy(to + at, from + at, n), std::memcpy(was + at, from + at, n);
        if (expect) std::memcpy(expect + at, from + at, n);
    };
    const auto word = [&](uint64_t at) {
        uint32_t a[2], b[2];
        std::memcpy(a, from + at, 8), std::memcpy(b, was + at, 8);
        const bool lo = a[0] != b[0], hi = a[1] != b[1];
        if (!lo && !hi) return;
        changed++;
        if (lo && hi) put(at, 8);
        else put(lo ? at : at + 4, 4);
    };
    for (; k + 64 <= size; k += 64) {
        uint64_t a[8], b[8], differs = 0;
        std::memcpy(a, from + k, 64), std::memcpy(b, was + k, 64);
        for (int i = 0; i < 8; i++) differs |= a[i] ^ b[i];
        if (differs)
            for (int i = 0; i < 8; i++) word(k + 8 * i);
    }
    for (; k + 8 <= size; k += 8) word(k);
    for (; k < size; k++)
        if (from[k] != was[k]) put(k, 1);
    return changed;
}

// Which part of a carried range is compared with guest memory before the next submit takes it over: all of it, until it
// was found right often enough; then an eighth in turn, for the large ones.
struct ResultsCheck {
    static constexpr uint32_t kTrusted = 600;
    static constexpr uint64_t kLarge = 64 << 10;
    uint32_t right = 0;  // times in a row
    uint64_t size = 0, round = 0;  // of the last one
    struct Part {
        uint64_t from, size;
    };
    // `now`: one more with every submit. A range that was not carried over in between, or has another size, starts again.
    Part next(uint64_t bytes, uint64_t now) {
        if (bytes != size || now != round + 1) right = 0;
        size = bytes, round = now;
        return part();
    }
    Part part() const {
        if (right < kTrusted || size < kLarge) return {0, size};
        const uint64_t each = size / 8 & ~63ull, k = right % 8;  // the last takes the rest
        return {each * k, k == 7 ? size - each * 7 : each};
    }
};

// Which results of a carried range stay on the GPU: the next submit goes on with them there, and guest memory gets every
// fourth, with all that changed since the one before. Large ones only (NieR's light lists, 5 MB a frame that only the GPU
// reads): counts and measurements that a game may look at are small. `left`: how many in a row stayed so far.
struct ResultsRest {
    static constexpr uint32_t kInARow = 3;
    static bool leave(uint64_t size, uint32_t left) { return size >= ResultsCheck::kLarge && left < kInARow; }
};

}  // namespace nx::nvn
