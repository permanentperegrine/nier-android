// A yes or no that only changes once it has been the other for a while: between two shots of a scene it may be off for a
// moment, and a single frame of it is no scene.
#pragma once

#include <cstdint>

namespace nier::live {

class Steady {
public:
    Steady(uint64_t on_after, uint64_t off_after) : on_after_(on_after), off_after_(off_after) {}

    // What it is now. From one thread.
    bool take(bool seen, uint64_t now) {
        if (seen == is_) since_ = 0;
        else if (!since_) since_ = now;
        else if (now - since_ >= (seen ? on_after_ : off_after_)) is_ = seen, since_ = 0;
        return is_;
    }

private:
    uint64_t on_after_, off_after_, since_ = 0;  // since when it has been the other, 0: it is not
    bool is_ = false;
};

}  // namespace nier::live
