#include "minimap_marks.h"

#include <algorithm>
#include <cmath>

namespace nier::live {

namespace {

constexpr size_t kKept = 16;
constexpr float kNear = 3;      // the middle of a quad is not quite the icon's place for some kinds
constexpr float kExact = 0.3f;  // all of them this near on average: no other frame is looked at

}  // namespace

void MinimapFrames::push(MinimapFrame f) {
    std::lock_guard lk(lock_);
    frames_.push_back(std::move(f));
    if (frames_.size() > kKept) frames_.pop_front();
}

bool MinimapFrames::last(MinimapFrame& out) const {
    std::lock_guard lk(lock_);
    if (frames_.empty()) return false;
    out = frames_.back();
    if (!down_) {
        for (MinimapMark& m : out.marks) m.y = -m.y, m.true_y = -m.true_y;
        for (int k = 3; k < 6; k++) out.world[k] = -out.world[k];
    }
    return true;
}

std::vector<MinimapMark> MinimapFrames::match(const std::vector<std::array<float, 2>>& at, std::vector<bool>* found, MinimapFrame* of) {
    std::lock_guard lk(lock_);
    std::vector<MinimapMark> best;
    std::vector<bool> best_known;
    size_t most = 0;
    float least = 0;
    bool best_down = down_;
    if (found) found->clear();
    if (at.empty()) return {};
    for (const bool down : {down_, !down_}) {
        if (down != down_ && sure_) break;
        const float sign = down ? 1.0f : -1.0f;
        for (size_t n = frames_.size(); n-- > 0;) {
            const std::vector<MinimapMark>& marks = frames_[n].marks;
            const auto apart = [&](size_t q, size_t m) { return std::hypot(at[q][0] - marks[m].x, at[q][1] - sign * marks[m].y); };
            std::vector<int> is(at.size(), -1);
            std::vector<bool> taken(marks.size());
            size_t count = 0;
            float sum = 0;
            for (size_t q = 0; q < at.size(); q++) {
                float nearest = kNear;
                // The next one in the game's order first: two may be at the same place.
                if (q < marks.size() && at.size() == marks.size() && !taken[q] && apart(q, q) < kExact) is[q] = int(q), nearest = apart(q, q);
                else
                    for (size_t m = 0; m < marks.size(); m++)
                        if (!taken[m] && apart(q, m) < nearest) is[q] = int(m), nearest = apart(q, m);
                if (is[q] < 0) continue;
                taken[size_t(is[q])] = true, count++, sum += nearest;
            }
            if (count * 10 < at.size() * 8 || count < most || (count == most && sum >= least)) continue;
            most = count, least = sum, best_down = down;
            if (of) {
                const MinimapFrame& f = frames_[n];
                of->wide = f.wide, of->scale = f.scale, of->frame = f.frame, of->time = f.time, of->placed = f.placed;
                for (int k = 0; k < 6; k++) of->world[k] = (k < 3 ? 1 : sign) * f.world[k];
            }
            best.assign(at.size(), {}), best_known.assign(at.size(), false);
            for (size_t q = 0; q < at.size(); q++)
                if (is[q] >= 0) {
                    MinimapMark& m = best[q] = marks[size_t(is[q])];
                    m.y *= sign, m.true_y *= sign, best_known[q] = true;
                }
            if (count == at.size() && sum < kExact * float(count)) break;
        }
    }
    // Which way is up shows only when they are not all on one height.
    if (most && !sure_ && least < kExact * float(most) && std::any_of(best.begin(), best.end(), [](const MinimapMark& m) { return std::fabs(m.y) > 2 * kNear; }))
        down_ = best_down, sure_ = true;
    if (found) *found = std::move(best_known);
    return best;
}

void MinimapTrust::take(bool map, bool listed, bool own) {
    if (own) {
        wrong_ = 0, right_++;
        if (failed_ && right_ >= 60 && again_ < 5) failed_ = false, again_++;
    } else if (map && listed) {
        right_ = 0, wrong_++;
        if (wrong_ >= 180) failed_ = true;
    }
}

std::vector<size_t> nearest_marks(const std::vector<MinimapMark>& all, size_t most) {
    std::vector<size_t> order(all.size());
    for (size_t k = 0; k < order.size(); k++) order[k] = k;
    if (order.size() <= most) return order;
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        if (all[a].objective != all[b].objective) return all[a].objective;
        return std::hypot(all[a].true_x, all[a].true_y) < std::hypot(all[b].true_x, all[b].true_y);
    });
    order.resize(most);
    std::sort(order.begin(), order.end());
    return order;
}

bool minimap_code_known(const std::function<uint32_t(uint64_t)>& word) {
    static constexpr struct { uint64_t from, to, hash; } kPlaces[] = {  // FNV-1a over the instructions, as in marker_quest_code.cpp
        {0x6bc810, 0x6bc8a0, 0x0103cc1fa4d45052ull},  // the window: its scale, middle and rectangle
        {0x6c61d8, 0x6c61f0, 0xb9315cbaed0b5513ull},  // takes the list of icons to draw
        {0x7fea14, 0x7fea44, 0xe0f7517da2b2c138ull},  // and is given it here
        {0x7ff1e0, 0x7ff23c, 0x59a9366417ffba6aull},  // objectives: of the people and things that are there,
        {0x7ffac0, 0x7ffb1c, 0x2036806333319259ull},
        {0x7ffe28, 0x7fffb8, 0x434ea439e8810d51ull},  // and of the map's lists
        {0x8001dc, 0x800228, 0x08880157cff957a1ull},  // the other icons of those lists
        {0x8014e0, 0x8020e0, 0x0afd4d9b428051feull},  // where an objective and where another icon is in the window
        {0x805034, 0x805058, 0x8abdeb7ea6830f81ull},  // and the circle of an area
    };
    for (const auto& p : kPlaces) {
        uint64_t h = 0xcbf29ce484222325ull;
        for (uint64_t at = p.from; at < p.to; at += 4) h = (h ^ word(at)) * 0x100000001b3ull;
        if (h != p.hash) return false;
    }
    return true;
}

}  // namespace nier::live
