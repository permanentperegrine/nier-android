#pragma once
// Whether the game changes a list the replay reads (nvn_input_watch.cpp, NX_WATCH_LIST).
#include <memory>
#include <string>

namespace nx::nvn {

namespace replay {
struct Range;
}
struct WatchedLists;
std::shared_ptr<const WatchedLists> watch_submit();                 // on the game's thread, as it submits
void watch_replay(std::shared_ptr<const WatchedLists> made);        // before that submit is replayed
void watch_draw(const std::string& fs, const replay::Range* uniforms, int count);  // a draw's fragment buffers

}  // namespace nx::nvn
