// The game's minimap, taken from the picture it presents, for the second screen (live.cpp). The game draws it at the
// bottom right in a frame with a small square on each corner; what is not opaque there is the scene behind it.
// Coordinates are those of a 1920x1080 picture.
#pragma once

#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace nier::live {

// The rectangle to copy (nvn_window_grab.h): the frame and a little around it.
constexpr int kGrabX = 1588, kGrabY = 773, kGrabWidth = 284, kGrabHeight = 282;

// Whether the copy (0xAABBGGRR texels, of any scale) shows the minimap's frame. The map in it can still be fading.
bool minimap_shown(const uint32_t* texels, int width, int height);

// The map inside the frame, as 0xAARRGGBB (Android's Bitmap). It is square.
std::vector<uint32_t> minimap_inside(const uint32_t* texels, int width, int height, int& side);

// The last whole map, through the game's fades: it hides its minimap while the player stands still, and the map goes
// before its frame does. While the scene shows through, the colours are no longer those the maps are painted with:
// a few known ones, and those a map kept for a while (each area's can differ).
class MapKeeper {
public:
    // A copy as for minimap_shown, and when. True when picture() is another one now.
    bool take(const uint32_t* texels, int width, int height, uint64_t now_ns);
    const std::vector<uint32_t>& picture() const { return *shown_; }  // as minimap_inside
    int side() const { return side_; }
    // What the last copy was, for the log.
    bool whole() const { return misses_ == 0; }
    bool framed() const { return framed_; }
    int known_percent() const { return percent_; }

private:
    using Texels = std::shared_ptr<const std::vector<uint32_t>>;
    struct Seen {
        uint64_t at;
        Texels texels;
    };
    struct Candidate {
        uint32_t colour;
        uint64_t since;
    };
    int known(const std::vector<uint32_t>& inside) const;  // percent of it
    void learn(const std::vector<uint32_t>& inside, bool opaque, uint64_t now_ns);

    Texels shown_ = std::make_shared<std::vector<uint32_t>>();
    int side_ = 0, misses_ = 1, hits_ = 0, percent_ = 0;
    bool framed_ = false;
    std::deque<Seen> recent_;  // whole maps of the last second
    std::vector<uint32_t> learned_;
    std::vector<Candidate> candidates_;
};

// A square picture enlarged by a whole number. The map is made of areas of one colour: between two of them the edge is
// drawn where a smooth enlargement has it, but as sharp as the new size allows.
std::vector<uint32_t> enlarge(const std::vector<uint32_t>& texels, int side, int times);
// The same for a picture that is clear in places, its alpha enlarged like its colours.
std::vector<uint32_t> enlarge_clear(std::vector<uint32_t> texels, int side, int times);

}  // namespace nier::live
