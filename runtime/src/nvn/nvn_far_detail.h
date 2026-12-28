// NX_FAR_DETAIL: distant objects in one of the game's own simpler versions sooner. The game's code reads this struct by its
// offsets (games/nier/far_detail.cpp), so its layout is fixed.
#pragma once

#include <cstdint>

namespace nx::nvn {

struct FarDetail {
    static constexpr int kLevels = 6;  // [0]: not drawn at all, [1 + k]: level k, where the last also stands for any later ones
    float from = 0;       // metres from the camera, and three times a thing's own radius more; nearer things stay as they are
    float size = 1;       // farther ones count as this much of their size when their level is chosen
    uint32_t counting = 0;
    uint32_t chosen[kLevels] = {};  // how often each was chosen; by several threads without locks, so a few get lost
};
static_assert(sizeof(FarDetail) == 36);

FarDetail& far_detail();  // the one in use
int perf_far_detail();    // 0 the game's, 1 sooner

}  // namespace nx::nvn
