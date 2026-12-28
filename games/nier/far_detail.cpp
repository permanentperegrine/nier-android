// An object of NieR has up to four versions, each with less detail. main+8c0f20 chooses for every mesh: the angle its bounding
// sphere takes up, as a share of half the view's, against a list the object brings (its first entry that the share reaches is the
// level; below the last it is the simplest, or for some objects nothing at all). Two instructions of it go through a stub here:
//   main+8c0fa8  fdiv s0, s1, s0   radius over distance: beyond FarDetail::from the radius counts as FarDetail::size of itself
//   main+8c1294  cmp w8, w20       the level is decided: counted while a test runs
// Nothing of the game's files or its lists changes, and with a size of 1 the choice is exactly the game's.
#include "far_detail.h"

#include <iterator>
#include <vector>

#include <nx/runtime.h>

#include "nvn/nvn_far_detail.h"

namespace nier::far_detail {

using namespace nx;

void install(uint64_t main, uint64_t size) {
    constexpr uint64_t kSize = 0x8c0fa4, kLevel = 0x8c1290;
    constexpr uint32_t size_sig[] = {0xbd4022e1, 0x1e201820, 0x1e2703e4};               // ldr s1, [x23, #0x20]; fdiv; fmov s4, wzr
    constexpr uint32_t level_sig[] = {0x2a0a03e8, 0x6b14011f, 0x1a94b108, 0x52800020};  // mov w8, w10; cmp; csel; mov w0, #1
    const auto known = [&](uint64_t at, const auto& sig) {
        if (at + sizeof sig > size) return false;
        for (size_t k = 0; k < std::size(sig); k++)
            if (ld<uint32_t>(main + at + 4 * k) != sig[k]) return false;
        return true;
    };
    if (!known(kSize, size_sig) || !known(kLevel, level_sig)) {
        log("nier: the choice of detail levels is not known in this version: left as it is");
        return;
    }
    // x16 = &far_detail(): x16, x17, s2 and s3 hold nothing of the function's in either place.
    std::vector<uint32_t> address;
    const uint64_t p = reinterpret_cast<uint64_t>(&nvn::far_detail());
    for (uint32_t k = 0; k < 4; k++)
        address.push_back((k ? 0xF2800010u : 0xD2800010u) | k << 21 | uint32_t(p >> 16 * k & 0xFFFF) << 5);  // movz, movk
    static_assert(offsetof(nvn::FarDetail, from) == 0 && offsetof(nvn::FarDetail, size) == 4 &&
                  offsetof(nvn::FarDetail, counting) == 8 && offsetof(nvn::FarDetail, chosen) == 12 && nvn::FarDetail::kLevels == 6);
    std::vector<uint32_t> smaller = address, count = address;
    smaller.insert(smaller.end(), {
        0xbd400202,  // ldr s2, [x16]
        0x1e222000,  // fcmp s0, s2
        0x5400006d,  // b.le 1f
        0xbd400602,  // ldr s2, [x16, #4]
        0x1e220821,  // fmul s1, s1, s2
        0x1e201820,  // 1: fdiv s0, s1, s0
    });
    count.insert(count.end(), {
        0xb9400a11,  // ldr w17, [x16, #8]
        0x34000111,  // cbz w17, 1f
        0x11000511,  // add w17, w8, #1
        0x7100163f,  // cmp w17, #5
        0x540000a8,  // b.hi 1f
        0x8b314a10,  // add x16, x16, w17, uxtw #2
        0xb9400e11,  // ldr w17, [x16, #12]
        0x11000631,  // add w17, w17, #1
        0xb9000e11,  // str w17, [x16, #12]
        0x6b14011f,  // 1: cmp w8, w20
    });
    const bool ok = patch_instruction(main + kSize + 4, smaller.data(), smaller.size()) &&
                    patch_instruction(main + kLevel + 4, count.data(), count.size());
    log("nier: detail of distant objects: %s", ok ? "can be lowered" : "not patched, as the game has it");
}

}  // namespace nier::far_detail
