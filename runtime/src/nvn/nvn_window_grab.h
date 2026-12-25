// A small rectangle of every presented picture, for the CPU: a second display that shows a piece of the game's HUD
// (NieR's minimap, games/nier/live_map.cpp). Copied on the GPU with the present and handed over when that submit has
// finished, a few frames later: nothing waits for it.
#pragma once

#include <cstdint>
#include <functional>

namespace nx::nvn {

struct WindowGrab {
    int x = 0, y = 0, width = 0, height = 0;  // on a 1920x1080 picture
    std::function<bool()> wanted;             // asked before each copy: false costs nothing
    // width x height texels as 0xAABBGGRR, on the thread that presents. The size is the picture's own (a 1280x720
    // picture gives 2/3 of the rectangle).
    std::function<void(const uint32_t*, int, int)> sink;
};
void set_window_grab(WindowGrab grab);  // from any thread, before the copies are wanted

}  // namespace nx::nvn
