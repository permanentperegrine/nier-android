// What the game itself says about the icons of its minimap, in the frame in which it places them: the second screen's map
// (own_map.h) had to infer all of it from the picture. The minimap's code puts icons only where its small window is, and
// keeps the objectives' inside that by moving them to its edge. Its window is a rectangle that every part of that code asks
// for, so while the minimap itself is not shown (the launcher's "Main screen minimap"), that code is told of a window that
// has no end: then each icon is drawn where it really is, and so are the circles of areas. In any case each objective's own
// place, size and quest are noted here as the game computes them.
//
// The drawing follows some frames later on another thread: the last frames are kept, and the quads are found in them by
// where they are, which is exact. The part without the runtime is tested in tests/minimap_marks_test.cpp.
#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

namespace nx {
struct CPU;
}

namespace nier::live {

struct MinimapMark {          // places are from the window's middle, in the minimap's units
    float x = 0, y = 0;       // where the game draws it
    float true_x = 0, true_y = 0;  // and where it is: elsewhere only for an objective that the small window holds
    int kind = 0;             // the game's number of its picture
    bool objective = false;
    float radius = 0;         // of an area, 0: none
    int quest = -1;           // as quest_of() in marker_quest.h; 0: the story
};
struct MinimapFrame {
    std::vector<MinimapMark> marks;  // in the order the game draws them
    bool wide = false;        // the window had no end
    float scale = 0;          // units for a metre
    uint64_t frame = 0, time = 0;
    // Where a place in the world is, from the window's middle: x = w0 X + w1 Z + w2, y = w3 X + w4 Z + w5.
    bool placed = false;
    double world[6] = {};
};

class MinimapFrames {
public:
    void push(MinimapFrame f);
    // The marks that quads with their middles at `at` are, one for each: null for one that is none of them. Empty when it is
    // no frame's picture.
    std::vector<MinimapMark> match(const std::vector<std::array<float, 2>>& at, std::vector<bool>* found = nullptr,
                                   MinimapFrame* of = nullptr);  // `of`: the frame, without its marks
    bool last(MinimapFrame& out) const;  // as the quads have their y, once a frame was found

private:
    mutable std::mutex lock_;
    std::deque<MinimapFrame> frames_;
    bool down_ = true;   // the game's y goes down the screen, as the quads' does; found out by the first match
    bool sure_ = false;
};

// Whether the icons drawn are those that the game's code tells of. If they are not for some time while it draws its map, the
// window is better left alone; it can have its way again when they are after all. Loading and menus say nothing: the same
// shader draws other things there, and the game's last list is from before.
class MinimapTrust {
public:
    // A frame. `map`: the game draws its map; `listed`: its list is from just now and has icons; `own`: they were drawn.
    void take(bool map, bool listed, bool own);
    bool failed() const { return failed_; }
    int wrong() const { return wrong_; }  // frames

private:
    bool failed_ = false;
    int wrong_ = 0, right_ = 0, again_ = 0;
};

// The game draws no more than this many: the objectives, and of the others those nearest to the player. `order`: which, as
// they were ordered.
constexpr size_t kMostMarks = 100;
std::vector<size_t> nearest_marks(const std::vector<MinimapMark>& all, size_t most = kMostMarks);

// Whether the game's code for this is that of update 1.0.3. `word` gives the instruction at an offset of the main module.
bool minimap_code_known(const std::function<uint32_t(uint64_t)>& word);

// Called by install_markers() of marker_quest.h, for whose function the hooks ask too.
void install_minimap(uint64_t base, const std::function<uint32_t(uint64_t)>& word);
void set_minimap_wide(std::function<bool()> wide);  // whether the window should have no end now; once, before the game runs or after
MinimapFrames& minimap_frames();

}  // namespace nier::live
