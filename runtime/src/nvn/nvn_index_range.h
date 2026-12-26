#pragma once
// The lowest and highest index of an index buffer, primitive restarts aside (nvn_written.cpp, for every indexed draw).
#include <algorithm>
#include <cstdint>
#include <limits>

namespace nx::nvn {

// False when there is none (no index, or only restarts). Written so that the compiler turns it into vector code: the
// restart value is the type's highest, so it never lowers the minimum, and it counts as 0 for the maximum.
template <class T>
bool index_range(const T* p, uint32_t count, uint32_t& lo, uint32_t& hi) {
    constexpr T restart = std::numeric_limits<T>::max();
    T mn = restart, mx = 0;
    for (uint32_t k = 0; k < count; k++) {
        const T v = p[k];
        mn = std::min(mn, v);
        mx = std::max(mx, T(v == restart ? T(0) : v));
    }
    lo = mn, hi = mx;
    return mn != restart;
}

inline bool index_range(const uint8_t* p, uint32_t count, uint32_t bytes, uint32_t& lo, uint32_t& hi) {
    if (bytes == 1) return index_range<uint8_t>(p, count, lo, hi);
    if (bytes == 2) return index_range<uint16_t>(reinterpret_cast<const uint16_t*>(p), count, lo, hi);
    return index_range<uint32_t>(reinterpret_cast<const uint32_t*>(p), count, lo, hi);
}

}  // namespace nx::nvn
