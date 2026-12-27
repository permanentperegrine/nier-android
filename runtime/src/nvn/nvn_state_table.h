// Decoded state objects, remembered by their bytes (NX_LEAN_RECORDING, nvn_state.cpp). The SDK driver's getters only read the
// few bytes the game's struct has, but each is a call into the guest and back. No dependency on the runtime:
// tests/state_table_test.cpp.
#pragma once

#include <array>
#include <cstdint>
#include <cstring>

namespace nx::nvn {

// One per kind of state and thread. The size of a kind (Bytes) is known from the SDK's headers, not from the game: so what is
// remembered is decoded again now and then, often at first. If it differs, this table answers nothing any more.
template <class T, size_t Bytes>
class StateTable {
    static_assert(Bytes <= 8);

public:
    uint64_t hits = 0, misses = 0;
    bool wrong = false;

    // `decode` asks the driver: T().
    template <class Decode>
    T get(const void* state, Decode&& decode) {
        if (wrong) return decode();
        uint64_t key = 0;
        std::memcpy(&key, state, Bytes);
        Entry& e = entries_[key * 0x9E3779B97F4A7C15ull >> 56];
        if (!e.used || e.key != key) {
            misses++;
            const T now = decode();
            e.key = key, e.used = 1, e.value = now;
            return now;
        }
        hits++;
        if (const uint32_t n = e.used++; n > kOften && n % kEvery) return e.value;
        const T now = decode();
        if (!(now == e.value)) wrong = true;
        return now;
    }

    static constexpr uint32_t kOften = 16, kEvery = 256;

private:
    struct Entry {
        uint64_t key = 0;
        uint32_t used = 0;
        T value{};
    };
    std::array<Entry, 256> entries_{};
};

}  // namespace nx::nvn
