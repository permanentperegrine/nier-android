// The search for the code around the change of the character, in a few hand-made instructions.
#include "pair_scan.h"

#include <cstdio>
#include <string>

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failures++; \
    } while (0)

int main() {
    constexpr uint64_t kBase = 0x4000000000;
    const auto bl = [](int from, int to) { return 0x94000000u | (uint32_t(to - from) & 0x3ffffff); };
    std::vector<uint32_t> text(1024, 0xd503201f);  // functions at words 0, 32, 64, 96, ...
    const auto fn = [&](int n) { return kBase + uint64_t(n) * 128; };
    text[0] = bl(0, 32);       // 0 calls 1
    text[33] = bl(33, 64);     // 1 calls 2 (the wanted one)
    text[65] = bl(65, 96);     // 2 calls 3
    text[128 + 1] = 0x52800000u | 0x64b8u << 5 | 8;   // 4: mov w8, #0x64b8
    text[128 + 2] = 0x72a00000u | 1u << 5 | 8;        //    movk w8, #1, lsl #16
    text[160 + 1] = 0xb9000000u | 0x5a4u / 4 << 10 | 1u << 5 | 8;  // 5: str w8, [x1, #0x5a4]
    text[192 + 1] = 0x90000000u | 1u << 29 | 3;       // 6: adrp x3, one page on
    text[192 + 2] = 0xf9400000u | 2u << 10 | 3u << 5 | 3;  // ldr x3, [x3, #16]
    text[224 + 1] = 0x90000000u | 1u << 29 | 3;       // 7: the same page, another place
    text[224 + 2] = 0xf9400000u | 3u << 10 | 3u << 5 | 3;
    std::vector<uint64_t> table;
    for (int n = 0; n < 12; n++) table.push_back(fn(n));
    const uint64_t name = kBase + 0x1800;
    const std::vector<uint64_t> names = {0, 0, 0, 0, name, fn(9), 0, 0, 0, 0};  // a name beside function 9
    const std::vector<std::pair<const uint64_t*, size_t>> pointers = {{table.data(), table.size()}, {names.data(), names.size()}};
    const nx::GuestCode code(kBase, text.data(), text.size(), pointers);

    nier::pair::Wanted w;
    w.functions = {fn(2)}, w.callers_of = {fn(2) + 4096 * 64}, w.names = {name}, w.globals = {kBase + 0x1010};
    w.fields = {{0x16400, 0x16500}}, w.flags = 0x5a4;
    const auto pieces = [&](uint64_t most) { return nier::pair::find_code(code, kBase, text.data(), text.size(), pointers, w, most); };
    const auto rank = [&](const std::vector<nier::pair::Piece>& p, int n) {
        int found = -1, times = 0;
        for (const auto& q : p)
            if (q.from == fn(n)) found = q.rank, times++;
        return times > 1 ? 99 : found;
    };
    auto p = pieces(1 << 20);
    CHECK(rank(p, 2) == 0 && rank(p, 3) == 1);
    CHECK(rank(p, 4) == 2 && rank(p, 5) == 2 && rank(p, 6) == 2 && rank(p, 7) == -1);
    CHECK(rank(p, 9) == 1 && rank(p, 0) == -1 && rank(p, 1) == -1);
    w.callers_of = {fn(2)};
    p = pieces(1 << 20);
    CHECK(rank(p, 1) == 1 && rank(p, 0) == 2 && rank(p, 2) == 0);
    p = pieces(256);  // room for two
    CHECK(p.size() == 2 && p[0].from == fn(2) && p[0].rank == 0);

    const uint8_t bytes[] = {'M', 'a', 'n', 'y'};
    CHECK(nier::pair::base64(bytes, 3) == "TWFu" && nier::pair::base64(bytes, 4) == "TWFueQ==" && nier::pair::base64(bytes, 2) == "TWE=");
    if (!failures) std::printf("pair_scan: ok\n");
    return failures != 0;
}
