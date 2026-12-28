// An object of NieR has up to four versions, each with less detail. main+8c0f20 chooses for every mesh: the angle its bounding
// sphere takes up, as a share of half the view's, against a list the object brings (its first entry that the share reaches is the
// level; below the last it is the simplest, or for some objects nothing at all). Two instructions of it go through a stub here:
//   main+8c0fa8  fdiv s0, s1, s0   radius over distance: beyond FarDetail::from and three radii more (the distance is
//                                  to the centre, and a house 40 m away fills the view) the radius counts as FarDetail::size of itself
//   main+8c1294  cmp w8, w20       the level is decided. What would vanish for that smaller size, but not for its own, gets the
//                                  last level of the list instead, or large things would be missing from a long view. Not the simplest
//                                  the object has: where the list is shorter than that, the game never shows it;
//                                  counted while a test runs
// The first leaves the share it used at [sp, #0x20] for the second: the function has the distance's point there, and is done with it.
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
    // x16 = &far_detail(): x16, x17, s2 and s3 hold nothing of the function's in either place. In the second x9 is the number
    // of limits, x11 where they are, s0 what the last one was compared with, w20 the simplest level.
    std::vector<uint32_t> address;
    const uint64_t p = reinterpret_cast<uint64_t>(&nvn::far_detail());
    for (uint32_t k = 0; k < 4; k++)
        address.push_back((k ? 0xF2800010u : 0xD2800010u) | k << 21 | uint32_t(p >> 16 * k & 0xFFFF) << 5);  // movz, movk
    static_assert(offsetof(nvn::FarDetail, from) == 0 && offsetof(nvn::FarDetail, size) == 4 &&
                  offsetof(nvn::FarDetail, counting) == 8 && offsetof(nvn::FarDetail, chosen) == 12 && nvn::FarDetail::kLevels == 6);
    std::vector<uint32_t> smaller = address, count = address;
    smaller.insert(smaller.end(), {
        0xbd400202,  // ldr s2, [x16]
        0x1e212823,  // fadd s3, s1, s1
        0x1e212863,  // fadd s3, s3, s1
        0x1e232842,  // fadd s2, s2, s3
        0x1e2e1003,  // fmov s3, #1
        0x1e222000,  // fcmp s0, s2
        0x5400006d,  // b.le 1f
        0xbd400603,  // ldr s3, [x16, #4]
        0x1e230821,  // fmul s1, s1, s3
        0xbd0023e3,  // 1: str s3, [sp, #32]
        0x1e201820,  // fdiv s0, s1, s0
    });
    count.insert(count.end(), {
        0x3100051f,  // cmn w8, #1
        0x540001a1,  // b.ne 2f
        0x7100053f,  // cmp w9, #1
        0x5400016b,  // b.lt 2f
        0xbd4023e2,  // ldr s2, [sp, #32]
        0x1e2e1003,  // fmov s3, #1
        0x1e232040,  // fcmp s2, s3
        0x540000ea,  // b.ge 2f
        0x8b294971,  // add x17, x11, w9, uxtw #2
        0xbc5fc223,  // ldur s3, [x17, #-4]
        0x1e220863,  // fmul s3, s3, s2
        0x1e232000,  // fcmp s0, s3
        0x51000531,  // sub w17, w9, #1
        0x1a88a228,  // csel w8, w17, w8, ge
        0x6b14011f,  // 2: cmp w8, w20
        0x1a94b108,  // csel w8, w8, w20, lt
        0xb9400a11,  // ldr w17, [x16, #8]
        0x34000111,  // cbz w17, 3f
        0x11000511,  // add w17, w8, #1
        0x7100163f,  // cmp w17, #5
        0x540000a8,  // b.hi 3f
        0x8b314a10,  // add x16, x16, w17, uxtw #2
        0xb9400e11,  // ldr w17, [x16, #12]
        0x11000631,  // add w17, w17, #1
        0xb9000e11,  // str w17, [x16, #12]
        0x6b14011f,  // 3: cmp w8, w20
    });
    const bool ok = patch_instruction(main + kSize + 4, smaller.data(), smaller.size()) &&
                    patch_instruction(main + kLevel + 4, count.data(), count.size());
    log("nier: detail of distant objects: %s", ok ? "can be lowered" : "not patched, as the game has it");
}

}  // namespace nier::far_detail
