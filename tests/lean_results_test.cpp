// apply_results and ResultsCheck (runtime/src/nvn/nvn_lean_results.h), against a plain version written here.
#include <cstdio>
#include <random>
#include <vector>

#include "nvn/nvn_lean_results.h"

using Bytes = std::vector<uint8_t>;

int main() {
    std::mt19937 rng(1);
    int failures = 0;
    for (int round = 0; round < 4000; round++) {
        const size_t size = rng() % 700;
        Bytes was(size), to(size), expect(size);
        for (size_t k = 0; k < size; k++) was[k] = uint8_t(rng()), to[k] = uint8_t(rng()), expect[k] = uint8_t(rng());
        Bytes from = was;
        for (int n = int(rng() % 12); n > 0 && size; n--) from[rng() % size] = uint8_t(rng());
        Bytes to2 = to, expect2 = expect;
        for (size_t k = 0; k < size;) {
            const size_t n = k + 4 <= size && k < size / 8 * 8 ? 4 : 1;
            if (std::memcmp(&from[k], &was[k], n))
                for (size_t i = k; i < k + n; i++) to2[i] = expect2[i] = from[i];
            k += n;
        }
        const bool with = round % 3;
        const Bytes untouched = expect;
        nx::nvn::apply_results(from.data(), was.data(), to.data(), with ? expect.data() : nullptr, size);
        if (to != to2 || was != from || expect != (with ? expect2 : untouched)) failures++;
    }
    for (const uint64_t size : {uint64_t(12), uint64_t(65535), uint64_t(65536), uint64_t(1040000), uint64_t(4096001)}) {
        nx::nvn::ResultsCheck c;
        for (uint64_t now = 1; now <= 601; now++, c.right++)
            if (const auto p = c.next(size, now); (p.from != 0 || p.size != size) != (now == 601 && size >= c.kLarge)) failures++;
        if (c.next(size, 602).size == size && size >= c.kLarge) failures++;
        if (c.next(size, 604).size != size) failures++;  // one was missed
        c.right = 700;
        if (c.next(size + 8, 605).size != size + 8) failures++;
        c.size = size;
        std::vector<bool> seen(size);
        for (int k = 0; k < 8; k++) {
            c.right = c.kTrusted + 5 + uint32_t(k);
            const auto p = c.part();
            if (p.from + p.size > size) return std::puts("FAILED: out of range"), 1;
            for (uint64_t i = p.from; i < p.from + p.size; i++) seen[i] = true;
        }
        for (const bool s : seen)
            if (!s) { failures++; break; }
    }
    // A chain of submits whose results mostly stay on the GPU (apply_write_back): guest memory gets every fourth, whole, with
    // what the guest itself wrote beside them kept; `before` is what the last one left there.
    {
        const size_t size = nx::nvn::ResultsCheck::kLarge;
        Bytes gpu(size), guest(size), before(size), expect(size);
        uint32_t left = 0;
        int applied = 0;
        for (int submit = 1; submit <= 40; submit++) {
            for (int n = 0; n < 50; n++) gpu[rng() % (size / 2)] = uint8_t(rng());
            if (nx::nvn::ResultsRest::leave(size, left)) {
                left++;
                continue;
            }
            nx::nvn::apply_results(gpu.data(), before.data(), guest.data(), expect.data(), size);
            left = 0, applied++;
            if (guest != gpu || expect != gpu || before != gpu) failures++;
        }
        if (applied != 10 || nx::nvn::ResultsRest::leave(size - 1, 0)) failures++;
    }
    std::printf("%d failed\n", failures);
    return failures != 0;
}
