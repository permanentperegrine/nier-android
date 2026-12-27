// GuestCode: function beginnings, calls and addresses out of a few hand-made instructions.
#include "guest_code.h"

#include <cstdio>

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) std::printf("line %d: %s\n", __LINE__, #x), failures++; \
    } while (0)

int main() {
    constexpr uint64_t kBase = 0x4000000000;
    std::vector<uint32_t> text(64, 0xd503201f);  // nop
    text[2] = 0x94000000u | 14;                  // word 2: bl word 16
    text[20] = 0x94000000u | (uint32_t(-12) & 0x3ffffff);  // word 20: bl word 8 (backwards)
    text[21] = 0x94000000u | 1000;               // out of the module: nothing
    text[17] = 0x90000000u | 1u << 29 | 3;       // adrp x3, one page on
    text[18] = 0x91000000u | 0x123u << 10 | 3u << 5 | 4;  // add x4, x3, #0x123
    text[22] = 0x90000000u | 0x7ffffu << 5 | 3u << 29 | 5;  // adrp x5, one page back
    text[23] = 0x91000000u | 8u << 10 | 5u << 5 | 5;
    const uint64_t table[] = {7, kBase + 40 * 4, kBase + 41 * 4 + 2, kBase + 64 * 4};
    const nx::GuestCode code(kBase, text.data(), text.size(), {{table, 4}});
    CHECK(code.start(kBase + 4) == kBase);
    CHECK(code.start(kBase + 8 * 4) == kBase + 8 * 4 && code.end(kBase + 8 * 4) == kBase + 16 * 4);
    CHECK(code.start(kBase + 20 * 4) == kBase + 16 * 4 && code.end(kBase + 20 * 4) == kBase + 40 * 4);
    CHECK(code.start(kBase + 63 * 4) == kBase + 40 * 4 && code.end(kBase + 50 * 4) == kBase + 64 * 4);
    CHECK(code.start(kBase + 64 * 4) == 0 && code.start(kBase - 4) == 0);
    CHECK((code.callees(kBase, kBase + 64 * 4) == std::set<uint64_t>{kBase + 8 * 4, kBase + 16 * 4}));
    CHECK((code.addresses(kBase + 16 * 4, kBase + 40 * 4) == std::vector<uint64_t>{kBase + 0x1123, kBase - 0x1000 + 8}));
    CHECK(nx::text_at("job\0", 8).empty() && nx::text_at("jobs", 64) == "jobs" && nx::text_at("a\x01zzzz", 6).empty());
    CHECK(nx::text_at("abcdefgh", 5) == "abcde");
    if (!failures) std::printf("guest_code: ok\n");
    return failures != 0;
}
