#include "live_map.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <unordered_map>

namespace nier::live {

namespace {

struct Picture {
    const uint32_t* texels;
    int width, height;

    int column(double x) const { return std::clamp(int((x - kGrabX) * width / kGrabWidth), 0, width - 1); }
    int row(double y) const { return std::clamp(int((y - kGrabY) * height / kGrabHeight), 0, height - 1); }
    uint32_t at(int x, int y) const {
        return texels[std::clamp(y, 0, height - 1) * width + std::clamp(x, 0, width - 1)];
    }
};

int channel(uint32_t t, int k) { return int(t >> (8 * k) & 0xff); }
int light(uint32_t t) { return (channel(t, 0) + channel(t, 1) + channel(t, 2)) / 3; }

// The corners' squares are opaque, always of one colour.
bool corner(const Picture& p, double x, double y) {
    static const int kColour[3] = {217, 212, 190};
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            const uint32_t t = p.at(p.column(x) + dx, p.row(y) + dy);
            bool same = true;
            for (int k = 0; k < 3; k++) same &= std::abs(channel(t, k) - kColour[k]) <= 5;
            if (same) return true;
        }
    return false;
}

}  // namespace

bool minimap_shown(const uint32_t* texels, int width, int height) {
    if (width < 100 || height < 100) return false;
    const Picture p{texels, width, height};
    const double left = 1597.5, right = 1857.5, top = 783.5, bottom = 1043.5;
    if (!corner(p, left, top) || !corner(p, right, top) || !corner(p, left, bottom) || !corner(p, right, bottom))
        return false;
    // The menus' paper has nearly the corners' colour, so the frame's line (half transparent) must show too, next to
    // the gap between it and the map. Behind a side of the frame the scene can be as light as the line is.
    int seen = 0, total = 0;
    for (double k = 12; k < 250; k += 6, total += 4) {
        const uint32_t pairs[4][2] = {
            {p.at(p.column(1600.5), p.row(top + k)), p.at(p.column(1603.8), p.row(top + k))},
            {p.at(p.column(1855.5), p.row(top + k)), p.at(p.column(1851.2), p.row(top + k))},
            {p.at(p.column(left + k), p.row(785.6)), p.at(p.column(left + k), p.row(789.2))},
            {p.at(p.column(left + k), p.row(1040.9)), p.at(p.column(left + k), p.row(1036.8))},
        };
        for (const auto& [line, gap] : pairs) seen += std::abs(light(line) - light(gap)) >= 6;
    }
    return seen * 5 >= total * 2;
}

std::vector<uint32_t> minimap_inside(const uint32_t* texels, int width, int height, int& side) {
    const double sx = double(width) / kGrabWidth, sy = double(height) / kGrabHeight;
    const int x0 = int(std::ceil((1607 - kGrabX) * sx)), y0 = int(std::ceil((792 - kGrabY) * sy));
    side = int(std::min(242 * sx, 242 * sy));
    std::vector<uint32_t> out(size_t(side) * side);
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            const uint32_t t = texels[(y0 + y) * width + x0 + x];
            out[size_t(y) * side + x] = 0xff000000u | (t & 0xff) << 16 | (t & 0xff00) | (t >> 16 & 0xff);
        }
    return out;
}

namespace {

constexpr uint64_t kMs = 1'000'000;

bool near(uint32_t a, uint32_t b) {
    for (int k = 0; k < 3; k++)
        if (std::abs(channel(a, k) - channel(b, k)) > 2) return false;
    return true;
}

// Whether there is an edge between the map and the gap around it, where the scene shows: without one, all of it is.
bool opaque(const uint32_t* texels, int width, int height) {
    const Picture p{texels, width, height};
    int seen = 0, total = 0;
    for (double k = 20; k < 240; k += 6, total += 4) {
        const double x = 1597.5 + k, y = 783.5 + k;
        seen += std::abs(light(p.at(p.column(1609.5), p.row(y))) - light(p.at(p.column(1603.8), p.row(y)))) >= 12;
        seen += std::abs(light(p.at(p.column(1846.5), p.row(y))) - light(p.at(p.column(1851.2), p.row(y)))) >= 12;
        seen += std::abs(light(p.at(p.column(x), p.row(794.5))) - light(p.at(p.column(x), p.row(789.2)))) >= 12;
        seen += std::abs(light(p.at(p.column(x), p.row(1031.5))) - light(p.at(p.column(x), p.row(1036.8)))) >= 12;
    }
    return seen * 2 >= total;
}

}  // namespace

int MapKeeper::known(const std::vector<uint32_t>& inside) const {
    // 0xAARRGGBB: of the prologue's factory and of the round hall in it.
    static const uint32_t kKnown[] = {0x8b8675, 0x514d43, 0x6a6554, 0xa49e8e, 0x4e4c43, 0xb7b19e, 0x676458};
    size_t n = 0;
    uint32_t last = 0;
    bool last_known = false;
    for (uint32_t t : inside) {
        if (t != last) {
            last = t, last_known = false;
            for (uint32_t c : kKnown) last_known |= near(t, c);
            for (uint32_t c : learned_) last_known |= near(t, c);
        }
        n += last_known;
    }
    return inside.empty() ? 0 : int(n * 100 / inside.size());
}

void MapKeeper::learn(const std::vector<uint32_t>& inside, bool is_opaque, uint64_t now_ns) {
    std::vector<Candidate> next;
    if (is_opaque) {
        std::unordered_map<uint32_t, size_t> count;
        for (uint32_t t : inside) count[t]++;
        for (const auto& [colour, n] : count) {
            if (n * 100 < inside.size() * 8) continue;
            uint64_t since = now_ns;
            for (const Candidate& c : candidates_)
                if (near(c.colour, colour)) since = std::min(since, c.since);
            if (now_ns - since < 700 * kMs) next.push_back({colour, since});
            else if (learned_.size() < 64) learned_.push_back(colour);
        }
    }
    candidates_ = std::move(next);
}

bool MapKeeper::take(const uint32_t* texels, int width, int height, uint64_t now_ns) {
    framed_ = minimap_shown(texels, width, height);
    percent_ = 0;
    if (framed_) {
        int side = 0;
        auto inside = std::make_shared<std::vector<uint32_t>>(minimap_inside(texels, width, height, side));
        percent_ = known(*inside);
        if (percent_ < 25) learn(*inside, opaque(texels, width, height), now_ns);
        else candidates_.clear();
        if (percent_ >= 25) {
            // A mixed colour can pass for a known one, but not for long.
            if (misses_ && ++hits_ < 5) return false;
            misses_ = 0;
            const bool same = side == side_ && *inside == *shown_;
            recent_.push_back({now_ns, same ? shown_ : inside});
            while (recent_.size() > 1 && recent_[1].at + 800 * kMs <= now_ns) recent_.pop_front();
            if (same) return false;
            shown_ = recent_.back().texels, side_ = side;
            return true;
        }
    } else {
        candidates_.clear();
    }
    // Gone, and not for a flash: what was taken just before may have been going already.
    hits_ = 0;
    if (++misses_ != 3 || recent_.empty()) return false;
    const Texels before = recent_.front().texels;
    recent_.clear();
    if (before == shown_ || before->size() != shown_->size()) return false;
    shown_ = before;
    return true;
}

std::vector<uint32_t> enlarge(const std::vector<uint32_t>& texels, int side, int times) {
    const int size = side * times;
    std::vector<uint32_t> out(size_t(size) * size);
    if (side < 4 || times < 1) return out;
    // Per output column (and row): the first of its four source texels, their Catmull-Rom weights, the nearest texel.
    struct Step {
        int at[4], nearest;
        float weight[4];
    };
    std::vector<Step> steps(size);
    for (int k = 0; k < size; k++) {
        const float p = (float(k) + 0.5f) / float(times) - 0.5f;
        const int i = int(std::floor(p));
        const float t = p - float(i);
        Step& s = steps[k];
        for (int j = 0; j < 4; j++) s.at[j] = std::clamp(i - 1 + j, 0, side - 1);
        s.nearest = std::clamp(int(std::lround(p)), 0, side - 1);
        s.weight[0] = t * (-0.5f + t * (1.0f - 0.5f * t));
        s.weight[1] = 1.0f + t * t * (-2.5f + 1.5f * t);
        s.weight[2] = t * (0.5f + t * (2.0f - 1.5f * t));
        s.weight[3] = t * t * (-0.5f + 0.5f * t);
    }
    struct Colour {
        float c[3], light;
    };
    std::vector<Colour> in(texels.size());
    for (size_t k = 0; k < in.size(); k++) {
        for (int j = 0; j < 3; j++) in[k].c[j] = float(texels[k] >> (8 * j) & 0xff);
        in[k].light = 0.11f * in[k].c[0] + 0.59f * in[k].c[1] + 0.3f * in[k].c[2];
    }
    // The darkest and the lightest texel around each one: the two colours an edge there is between.
    std::vector<int> dark(in.size()), bright(in.size());
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            int lo = y * side + x, hi = lo;
            for (int j = std::max(0, y - 1); j <= std::min(side - 1, y + 1); j++)
                for (int i = std::max(0, x - 1); i <= std::min(side - 1, x + 1); i++) {
                    const int k = j * side + i;
                    if (in[k].light < in[lo].light) lo = k;
                    if (in[k].light > in[hi].light) hi = k;
                }
            dark[y * side + x] = lo, bright[y * side + x] = hi;
        }
    std::vector<Colour> row(side);
    for (int y = 0; y < size; y++) {
        const Step& v = steps[y];
        for (int x = 0; x < side; x++)
            for (int j = 0; j < 3; j++) {
                float sum = 0;
                for (int k = 0; k < 4; k++) sum += v.weight[k] * in[v.at[k] * side + x].c[j];
                row[x].c[j] = sum;
            }
        for (int x = 0; x < size; x++) {
            const Step& h = steps[x];
            const int here = v.nearest * side + h.nearest;
            const Colour &lo = in[dark[here]], &hi = in[bright[here]];
            const float range = hi.light - lo.light;
            if (range < 1) {
                out[size_t(y) * size + x] = texels[here];
                continue;
            }
            float c[3];
            for (int j = 0; j < 3; j++) {
                c[j] = 0;
                for (int k = 0; k < 4; k++) c[j] += h.weight[k] * row[h.at[k]].c[j];
            }
            const float light = 0.11f * c[0] + 0.59f * c[1] + 0.3f * c[2];
            float t = std::clamp(((light - lo.light) / range - 0.5f) * 1.7f + 0.5f, 0.0f, 1.0f);
            t = t * t * (3 - 2 * t);
            const float edge = std::clamp((range - 6) / 20, 0.0f, 1.0f);  // faint differences stay smooth
            uint32_t texel = 0xff000000u;
            for (int j = 0; j < 3; j++) {
                const float sharp = lo.c[j] + (hi.c[j] - lo.c[j]) * t;
                texel |= uint32_t(std::clamp(c[j] + (sharp - c[j]) * edge, 0.0f, 255.0f) + 0.5f) << (8 * j);
            }
            out[size_t(y) * size + x] = texel;
        }
    }
    return out;
}

std::vector<uint32_t> enlarge_clear(std::vector<uint32_t> texels, int side, int times) {
    std::vector<uint32_t> cover(texels.size());
    bool clear = false;
    for (size_t k = 0; k < texels.size(); k++) {
        const uint32_t a = texels[k] >> 24;
        cover[k] = a * 0x010101u;
        clear |= a != 255;
        if (a == 0) texels[k] = 0x4f4a42;  // what is behind the map (SecondScreen.java): it bleeds into the edge
    }
    std::vector<uint32_t> out = enlarge(texels, side, times);
    if (!clear) return out;
    cover = enlarge(cover, side, times);
    for (size_t k = 0; k < out.size(); k++) out[k] = (out[k] & 0xffffffu) | cover[k] << 24;
    return out;
}

}  // namespace nier::live
