// The indirect light's halves without the search (still_light.h): what they add up, and when a part is known to stay as it is.
#include "still_light.h"

#include <cstdio>
#include <vector>

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failures++; \
    } while (0)

using namespace nier::light;

template <typename T>
void put(std::vector<uint8_t>& v, size_t at, T x) { std::memcpy(v.data() + at, &x, sizeof x); }
template <typename T>
uint64_t address(const T* p) { return reinterpret_cast<uint64_t>(p); }

// `values` values of four floats, the change of the whole in the one before the last.
std::vector<uint8_t> input(int values, float change) {
    std::vector<uint8_t> v(0x20 + size_t(values) * 16);
    put(v, 0x14, uint32_t(v.size()));
    put(v, 0x20 + size_t(values - 2) * 16 + 12, change);
    return v;
}

int main() {
    // Two inputs, five blocks: block b weights them with b and 1000.
    constexpr int kBlocks = 5, kInputs = 2;
    std::vector<uint8_t> part(0x20 + kBlocks * 0x20 + kBlocks * 32);
    put(part, 8, kBlocks), put(part, 12, kInputs), put(part, 0x10, uint16_t(4)), put(part, 0x12, uint16_t(2));
    for (int b = 0; b < kBlocks; b++) {
        const size_t e = 0x20 + size_t(b) * 0x20, data = 0x20 + kBlocks * 0x20 + size_t(b) * 32;
        put(part, e + 8, uint16_t(1)), put(part, e + 12, uint16_t(kInputs)), put(part, e + 16, int32_t(data - e));
        // One index (2 bytes, padded to 4), one of 4 bytes, two of 2 bytes, then the weights.
        put(part, data + 12, uint16_t(b)), put(part, data + 14, uint16_t(1000));
    }
    auto one = input(3, 0.5f), two = input(6, 2.0f);
    const uint64_t inputs[] = {address(one.data()), address(two.data())};
    float v[kInputs];
    CHECK(changes(inputs, kInputs, v) && v[0] == 0.5f && v[1] == 2.0f && !all_zero(v, kInputs));
    std::vector<float> noted(kBlocks + 2, 1.0f);
    add_changes(address(part.data()), kBlocks, v, kInputs, noted.data());
    for (int b = 0; b < kBlocks; b++) CHECK(noted[size_t(b)] == (0.5f * float(b) + 2000.0f) / kWhole + 1.0f);
    CHECK(noted[kBlocks] == 1.0f);
    const uint64_t none[] = {0, 0};
    CHECK(changes(none, kInputs, v) && all_zero(v, kInputs));
    put(two, 0x18, 1u);
    CHECK(changes(inputs, kInputs, v) && v[1] == 0);
    put(two, 0x18, 0u), put(two, 0x1c, 7u);
    CHECK(!changes(inputs, kInputs, v));
    put(two, 0x1c, 0u);

    // What a solve is decided by: every part of it counts, what it does not read does not.
    std::vector<uint8_t> task(0x70), picture(8 * 2 * 4);
    put(task, 0x34, 8u), put(task, 0x48, address(picture.data())), put(task, 0x60, address(noted.data()));
    const uint64_t t = address(task.data()), p = address(part.data());
    const uint64_t first = decided_by(t, p, inputs);
    CHECK(first && decided_by(t, p, inputs) == first);
    auto differs = [&](uint8_t& byte) {
        byte ^= 0x80;
        const bool r = decided_by(t, p, inputs) != first;
        byte ^= 0x80;
        return r;
    };
    CHECK(differs(one[0]) && differs(one.back()) && differs(two[0x20 + 7]) && differs(task[0x38]) && differs(task[0x68]));
    CHECK(differs(reinterpret_cast<uint8_t*>(noted.data())[2]) && differs(reinterpret_cast<uint8_t*>(noted.data())[kBlocks * 4 + 7]));
    CHECK(differs(picture[3]) && differs(picture[8 * 4 + 15]) && !differs(picture[16]) && !differs(task[0x10]));
    CHECK(decided_by(t, p, inputs) == first && decided_by(t, p, none) != first);
    put(task, 0x50, 1ull), put(task, 0x58, 1ull);
    CHECK(decided_by(t, p, inputs) == 0);

    Still still;
    CHECK(still.ask(p) && !still.same(p, first));
    still.solved(p, first, first, false);  // it solved something
    CHECK(!still.same(p, first));
    still.solved(p, first, first + 1, true);  // nothing solved, but its notes changed
    CHECK(!still.same(p, first) && !still.same(p, first + 1));
    still.solved(p, first, first, true);
    CHECK(still.same(p, first) && !still.same(p, first + 1) && !still.same(p + 8, first));
    for (int k = 0; k < 6; k++) still.solved(p, first, 0, false);
    int asked = 0;
    for (int k = 0; k < 80; k++) asked += still.ask(p);
    CHECK(asked == 10 && !still.same(p, first));
    still.solved(p, first, first, true);
    CHECK(still.ask(p) && still.ask(p) && still.same(p, first));

    if (!failures) std::printf("still_light: ok\n");
    return failures != 0;
}
