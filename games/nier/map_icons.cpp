#include "map_icons.h"

#include <algorithm>
#include <cmath>

#include "own_map.h"

namespace nier::live {

namespace {

constexpr double kReach = 100;       // from the window's middle to the outer edge of an icon that is held inside
constexpr double kUnknown = 100000;  // how far away an icon is put while its distance is not known
constexpr size_t kSights = 48;
constexpr double kStep = 2;          // between the places of two sights, on the screen
constexpr double kSpread = 0.006;    // the directions have to differ by this much, in radians
constexpr double kMoved = 0.05;      // an icon this far off its known direction has another place now
constexpr double kOther = 0.35;      // and this far off, it is another icon
constexpr int kForget = 90;          // frames

uint64_t key(const MapQuad& q) { return q.part ? q.part : q.picture; }

}  // namespace

// The point nearest to all lines of sight. False when they are too much alike, or do not meet in one point ahead.
bool MapIcons::cross(Icon& icon) const {
    const auto& s = icon.sights;
    if (s.size() < 3) return false;
    double lowest = 0, highest = 0;
    for (const Sight& k : s) {
        const double a = std::atan2(s[0].way.x * k.way.y - s[0].way.y * k.way.x, s[0].way.x * k.way.x + s[0].way.y * k.way.y);
        lowest = std::min(lowest, a), highest = std::max(highest, a);
    }
    const double spread = highest - lowest;
    if (spread < kSpread) return false;
    double xx = 0, xy = 0, yy = 0, bx = 0, by = 0;
    const Place o = s.back().from;
    for (const Sight& k : s) {
        const double nx = -k.way.y, ny = k.way.x, d = nx * (k.from.x - o.x) + ny * (k.from.y - o.y);
        xx += nx * nx, xy += nx * ny, yy += ny * ny, bx += nx * d, by += ny * d;
    }
    const double det = xx * yy - xy * xy;
    if (det <= 0) return false;
    const Place at{o.x + (yy * bx - xy * by) / det, o.y + (xx * by - xy * bx) / det};
    double off = 0;
    for (const Sight& k : s) {
        const double x = at.x - k.from.x, y = at.y - k.from.y;
        if (x * k.way.x + y * k.way.y <= 0) return false;
        off = std::max(off, std::fabs(std::atan2(k.way.x * y - k.way.y * x, k.way.x * x + k.way.y * y)));
    }
    if (off > spread / 10) return false;
    icon.at = at;
    return true;
}

void MapIcons::place(const std::vector<MapQuad>& maps, std::vector<MapQuad>& marks) {
    held_ = found_ = 0;
    if (maps.empty()) return;
    // The pieces of a map differ in where they are only.
    const MapQuad& any = maps.front();
    const double a = any.m[0], b = any.m[1], c = any.m[3], d = any.m[4], det = a * d - b * c;
    if (std::fabs(det) < 1e-6) return;
    const auto on_plane = [&](double x, double y) { return Place{(d * x - b * y) / det, (a * y - c * x) / det}; };
    const auto on_screen = [&](double x, double y) { return Place{a * x + b * y, c * x + d * y}; };
    const auto usable = [&](const MapQuad& q) {
        return key(q) && std::fabs(q.m[0] - a) + std::fabs(q.m[1] - b) + std::fabs(q.m[3] - c) + std::fabs(q.m[4] - d) < 1e-4;
    };
    const MapQuad* known = nullptr;
    for (const MapQuad& q : maps)
        if (!known && usable(q) && pieces_.count(key(q))) known = &q;
    if (!known) {  // another area, or its pictures are on the way
        const auto first = std::find_if(maps.begin(), maps.end(), usable);
        clear();
        if (first == maps.end()) return;
        known = &*first;
        pieces_[key(*known)] = {};
    }
    const Place base = pieces_[key(*known)];
    for (const MapQuad& q : maps) {
        if (!usable(q) || pieces_.count(key(q))) continue;
        const Place p = on_plane(double(q.m[2]) - known->m[2], double(q.m[5]) - known->m[5]);
        pieces_[key(q)] = {base.x + p.x, base.y + p.y};
    }
    Place player = on_plane(kMapX - double(known->m[2]), kMapY - double(known->m[5]));
    player.x += base.x, player.y += base.y;

    std::vector<bool> taken(icons_.size());
    for (MapQuad& q : marks) {
        if (!q.icon) continue;
        const double x = double(q.m[2]) - kMapX, y = double(q.m[5]) - kMapY, length = std::hypot(x, y);
        const double edge = std::max(std::fabs(x) + (q.right - q.left) / 2, std::fabs(y) + (q.bottom - q.top) / 2);
        const bool held = std::fabs(edge - kReach) < 0.05;
        // The same icon in the frames before: the nearest with this picture.
        size_t best = icons_.size();
        double nearest = 30;
        for (size_t k = 0; k < taken.size(); k++) {
            const double apart = std::hypot(icons_[k].shown.x - x, icons_[k].shown.y - y);
            if (!taken[k] && icons_[k].part == key(q) && apart < nearest) best = k, nearest = apart;
        }
        if (best == icons_.size()) {  // or the only one
            size_t count = 0, only = 0;
            for (size_t k = 0; k < taken.size(); k++)
                if (icons_[k].part == key(q)) count++, only = k;
            if (count == 1 && !taken[only]) best = only;
        }
        if (best == icons_.size()) icons_.emplace_back().part = key(q);
        if (best < taken.size()) taken[best] = true;
        Icon& icon = icons_[best];
        icon.missing = 0, icon.shown = {x, y};
        const Place way = on_plane(x, y);
        if (!held) {
            icon.at = {player.x + way.x, player.y + way.y}, icon.known = true, icon.held = 0;
            icon.sights.clear();
            continue;
        }
        held_++;
        const double norm = std::hypot(way.x, way.y);
        const Sight sight{player, {way.x / norm, way.y / norm}};
        const auto off = [&](const Place& at) {
            const double tx = at.x - player.x, ty = at.y - player.y;
            return std::fabs(std::atan2(sight.way.x * ty - sight.way.y * tx, sight.way.x * tx + sight.way.y * ty));
        };
        if (icon.known && off(icon.at) > kMoved) {  // it moves, or it is another one
            const double distance = std::hypot(icon.at.x - player.x, icon.at.y - player.y);
            icon.known = off(icon.at) < kOther;
            icon.at = {player.x + sight.way.x * distance, player.y + sight.way.y * distance};
            icon.sights.clear();
        }
        const auto step = [&](const Place& from) {
            const Place s = on_screen(player.x - from.x, player.y - from.y);
            return std::hypot(s.x, s.y);
        };
        if (icon.sights.empty() || step(icon.sights.back().from) > kStep) {
            // Another objective: nothing from before counts. The player cannot have gone so far between two frames.
            if (!icon.sights.empty()) {
                const Sight& s = icon.sights.back();
                const double turn = std::fabs(std::atan2(s.way.x * sight.way.y - s.way.y * sight.way.x,
                                                         s.way.x * sight.way.x + s.way.y * sight.way.y));
                if (!icon.known && turn > kOther) icon.sights.clear();
            }
            icon.sights.push_back(sight);
            if (icon.sights.size() > kSights) icon.sights.erase(icon.sights.begin());
            if (cross(icon)) icon.known = true;
            else if (icon.sights.size() == kSights) icon.sights.erase(icon.sights.begin(), icon.sights.begin() + kSights / 2);
        }
        // In the first frames it may be one that is only passing the square's edge.
        if (!icon.known && ++icon.held < 4) continue;
        double distance = kUnknown;
        if (icon.known) {
            const Place s = on_screen(icon.at.x - player.x, icon.at.y - player.y);
            distance = std::max(length, std::hypot(s.x, s.y));
            found_++;
        }
        q.m[2] = float(kMapX + x / length * distance), q.m[5] = float(kMapY + y / length * distance);
        q.far = true;
    }
    for (size_t k = 0; k < taken.size(); k++)
        if (!taken[k]) icons_[k].missing++;
    std::erase_if(icons_, [](const Icon& i) { return i.missing > kForget; });
}

}  // namespace nier::live
