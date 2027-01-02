#include "map_icons.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "own_map.h"

namespace nier::live {

namespace {

constexpr double kReach = 100;       // from the window's middle to the outer edge of an icon that is held inside
constexpr double kUnknown = 100000;  // how far away an icon is put while its distance is not known
constexpr size_t kSights = 48;
constexpr double kStep = 2;          // between the places of two sights, on the screen
constexpr double kSpread = 0.006;    // the directions have to differ by this much, in radians
constexpr double kMoved = 0.05;      // an icon this far off its known direction has another place now
constexpr double kSame = 30;         // an icon is that of the last frame when it is this near to where that would be
constexpr float kCircle = 71;        // an area's quads reach this far from their middle
constexpr float kRing = 0.89f;       // of that: its outline
constexpr double kAt = 10;           // an area is that of the last frame when it is this near to it
constexpr double kInside = 55;       // an icon this near to the window's middle would be drawn, and not faint, if it were there
constexpr double kSure = 1;          // an icon at the edge is held when its place is this far from there
constexpr double kHeld = 4;          // a held icon is one with a known place when that one would be held this near to it
constexpr double kTogether = 5;      // from the square's edge, for an icon that may be held there
constexpr double kOffset = 2.5;    // as kTogether, once it is known that its kind is held there
constexpr double kSlid = 3;         // more than an icon that stays where it is seems to move
constexpr int kOwn = 10;             // Icon::own
constexpr double kMine = 8;          // an icon is an area's when it is held this near to where that one's would be
constexpr double kRound = 130;       // the game draws an area's circle when its middle is this near, and some way further
constexpr double kNear = 12;         // as kSame, for the icons that are not held
constexpr double kStray = 8;         // one that is this far from where it was first seen moves
constexpr double kWander = 40;       // and can be this far from where it was when it comes back
constexpr double kSamePlace = 8;     // a piece this near to another one of its size has taken its place
constexpr size_t kMostPieces = 80, kMostRest = 40;  // 1 MB each, those of the last minutes 4
constexpr int kPlaced = 60;          // frames at its place, for one that is kept
constexpr size_t kMostInAll = 100;    // with the maps from before
constexpr size_t kMostIcons = 1200;  // quads: the game draws an icon as up to 6
constexpr int kGone = 30, kDone = 5, kSeen = 45;  // frames
constexpr int kForget = 90;          // frames

constexpr double kOff = 24, kAgree = 3;  // on the plane: how far the list's places may be off, and how much that may differ
constexpr double kSureOff = 12;      // as kOff, when the scale is known
constexpr double kCell = 32;         // more than either
constexpr double kThere = 3;         // a drawn icon this near to a place of the list is the one of the list
constexpr double kCovers = 25;       // on the plane: one that is kept this near is

uint64_t key(const MapQuad& q) { return q.part ? q.part : q.picture; }
bool is_circle(const MapQuad& q) {
    return !q.icon && std::fabs(q.left + kCircle) < 1 && std::fabs(q.top + kCircle) < 1 && std::fabs(q.right - kCircle) < 1;
}

}  // namespace

bool same_ground(const MapPiece& a, const MapPiece& b) {
    return std::hypot(a.x + a.look.left - b.x - b.look.left, a.y + a.look.top - b.y - b.look.top) < kSamePlace &&
           std::hypot(a.x + a.look.right - b.x - b.look.right, a.y + a.look.bottom - b.y - b.look.bottom) < kSamePlace;
}

bool same_map(const std::vector<MapPiece>& a, const std::vector<MapPiece>& b, double& dx, double& dy) {
    bool any = false;
    for (const MapPiece& p : a)
        for (const MapPiece& o : b) {
            if (p.part != o.part || p.plain || o.plain) continue;
            const double x = o.x - p.x, y = o.y - p.y;
            if (any && std::hypot(x - dx, y - dy) > kSamePlace) return false;
            if (!any) dx = x, dy = y, any = true;
        }
    return any;
}

std::vector<MapPiece> MapIcons::pieces() const {
    std::vector<MapPiece> out;
    for (const auto& [k, look] : looks_) {
        const auto s = seen_.find(k);
        if (s == seen_.end() || s->second.right < kPlaced || s->second.wrong * 20 > s->second.right) continue;
        const Place at = pieces_.at(k);
        out.push_back({k, at.x, at.y, look, false});
        out.back().look.part = k;
    }
    return out;
}

void MapIcons::picture(uint64_t part, uint64_t picture) {
    if (const auto l = looks_.find(part); l != looks_.end() && !drawn_.count(part)) l->second.picture = picture;
}

// The pieces kept of this map from earlier starts, once one of them is there.
void MapIcons::join() {
    if (saved_.empty()) return;
    const auto certain = [&](uint64_t k) {
        const auto s = seen_.find(k);
        return s != seen_.end() && s->second.right >= kPlaced / 4 && s->second.wrong * 20 <= s->second.right;
    };
    std::vector<MapPiece> here;
    for (uint64_t k : drawn_)
        if (certain(k)) here.push_back({k, pieces_.at(k).x, pieces_.at(k).y, {}, false});
    for (const auto& map : saved_) {
        double dx = 0, dy = 0;
        if (!same_map(here, map, dx, dy)) continue;
        for (MapPiece p : map) {
            p.x -= dx, p.y -= dy;
            if (looks_.count(p.part) || drawn_.count(p.part)) continue;
            const bool other = std::any_of(looks_.begin(), looks_.end(), [&](const auto& l) {
                const Place at = pieces_.at(l.first);
                return same_ground({l.first, at.x, at.y, l.second, false}, p);
            });
            if (other) continue;
            pieces_[p.part] = {p.x, p.y}, looks_[p.part] = p.look;
            seen_[p.part].right = std::max(seen_[p.part].right, kPlaced);
        }
    }
}

void MapIcons::clear() {
    if (!icons_.empty() || !told_.empty()) clears_++;
    if (!pieces_.empty()) before_.push_back({std::move(pieces_), std::move(looks_), std::move(icons_)});
    while (!before_.empty() && pictures().size() > kMostInAll) before_.erase(before_.begin());
    pieces_.clear(), looks_.clear(), icons_.clear(), frames_ = 0;
    told_.clear(), told_at_.clear(), objectives_.clear();
    markers_.clear(), aligned_ = false, agree_ = 0, shift_ = {};
}

bool MapIcons::icon_at(Place at) const {
    return std::any_of(icons_.begin(), icons_.end(), [&](const Icon& i) { return i.known && std::hypot(i.at.x - at.x, i.at.y - at.y) < kCovers; });
}

void MapIcons::set_markers(const std::vector<MapMarker>& markers, double scale, double left, double top, bool sure) {
    if (pieces_.empty()) return;
    if (sure != sure_) aligned_ = false, agree_ = 0, shift_ = {};
    sure_ = sure;
    std::vector<Marker> now;
    for (const MapMarker& m : markers) now.push_back({{scale * m.x + left, scale * m.y + top}, m.kind, m.id, false});
    // The icons by where they are: this runs between the game's frames.
    const auto cell = [](double v) { return int64_t(std::floor(v / kCell)); };
    std::map<std::pair<int64_t, int64_t>, std::vector<const Icon*>> grid;
    for (const Icon& i : icons_)
        if (i.known) grid[{cell(i.at.x), cell(i.at.y)}].push_back(&i);
    const auto near = [&](const Place& at, double most, const auto& found) {
        for (int64_t dx = -1; dx <= 1; dx++)
            for (int64_t dy = -1; dy <= 1; dy++) {
                const auto g = grid.find({cell(at.x) + dx, cell(at.y) + dy});
                if (g == grid.end()) continue;
                for (const Icon* i : g->second)
                    if (const Place o{i->at.x - at.x, i->at.y - at.y}; std::hypot(o.x, o.y) < most) found(*i, o);
            }
    };
    // How far they are off: what most of the icons say that have places near them.
    std::vector<Place> off;
    std::vector<size_t> of;
    std::set<const Icon*> with_any;
    for (size_t k = 0; k < now.size(); k++)
        near(now[k].at, kOff, [&](const Icon& i, const Place& o) {
            if (i.area || i.pins || i.moves || off.size() >= 600) return;
            off.push_back(o), of.push_back(k), with_any.insert(&i);
        });
    const size_t icons = with_any.size();
    size_t most = 0;
    Place best;
    for (size_t c = 0; c < off.size(); c += off.size() / 80 + 1) {
        const Place o = off[c];
        std::vector<size_t> with;
        Place sum;
        size_t n = 0;
        for (size_t k = 0; k < off.size(); k++) {
            if (std::hypot(off[k].x - o.x, off[k].y - o.y) >= kAgree) continue;
            with.push_back(of[k]), sum.x += off[k].x, sum.y += off[k].y, n++;
        }
        std::sort(with.begin(), with.end());
        const size_t places = size_t(std::unique(with.begin(), with.end()) - with.begin());
        if (places > most && 2 * n >= icons) most = places, best = {sum.x / double(n), sum.y / double(n)};
    }
    // One is enough when it is only off by what the camera's height makes it.
    if (most >= (!sure ? 3 : std::hypot(best.x, best.y) < kSureOff ? 1 : 2)) shift_ = best, agree_ = int(most);
    aligned_ = sure || agree_;
    for (Marker& m : now) m.at.x += shift_.x, m.at.y += shift_.y, near(m.at, kCovers, [&](const Icon&, const Place&) { m.covered = true; });
    if (aligned_) markers_ = std::move(now);
    else markers_.clear();
}

bool MapIcons::Kind::shown() const {
    const auto n = std::count_if(drawn.begin(), drawn.end(), [](const auto& d) { return d.second; });
    if (taught && drawn.empty()) return true;
    return !look.empty() && n > 0 && 2 * size_t(n) >= drawn.size();
}

MapIcons::MarkerCounts MapIcons::markers() const {
    MarkerCounts c;
    c.listed = int(markers_.size()), c.agree = agree_, c.shown = marked_, c.kinds = int(kinds_.size());
    c.off_x = shift_.x, c.off_y = shift_.y;
    for (const auto& [k, kind] : kinds_) {
        c.known_kinds += kind.shown();
        for (const auto& [id, drawn] : kind.drawn) c.refused += !drawn;
    }
    return c;
}

// What the game draws, or does not, at the places of the list that are inside its window. `m`: the map's four factors.
void MapIcons::look_at_markers(const std::vector<MapQuad>& marks, const float* m) {
    for (const Marker& k : markers_) {
        const double x = k.at.x - player_.x, y = k.at.y - player_.y, sx = m[0] * x + m[1] * y, sy = m[3] * x + m[4] * y;
        const double far = std::max(std::fabs(sx), std::fabs(sy));
        if (far > kInside) continue;  // all of it, and not faint
        std::vector<MapQuad> look;
        for (const MapQuad& q : marks) {
            if (!q.icon || q.show != MapQuad::kPlain || std::hypot(q.m[2] - kMapX - sx, q.m[5] - kMapY - sy) > kThere) continue;
            look.push_back(q);
            look.back().m[2] -= float(kMapX + sx), look.back().m[5] -= float(kMapY + sy);
        }
        if (!look.empty()) {
            Kind& kind = kinds_[k.kind];
            if (kind.look.size() == look.size() && !kind.taught)
                for (size_t n = 0; n < look.size(); n++) look[n].alpha = std::max(look[n].alpha, kind.look[n].alpha);
            kind.taught = false, kind.look = std::move(look), kind.drawn[k.id] = true;
            absent_.erase(k.id);
        } else if (++absent_[k.id] > kSeen) {
            kinds_[k.kind].drawn[k.id] = false;
        }
    }
}

void MapIcons::add_markers(std::vector<MapQuad>& more, const float* m) {
    marked_ = 0;
    std::map<uint32_t, bool> shown;
    for (const auto& [k, kind] : kinds_) shown[k] = kind.shown();
    for (const Marker& k : markers_) {
        const auto s = shown.find(k.kind);
        if (s == shown.end() || !s->second || k.covered || more.size() > kMostIcons) continue;
        const Kind& kind = kinds_[k.kind];
        if (const auto d = kind.drawn.find(k.id); d != kind.drawn.end() && !d->second) continue;
        const double x = k.at.x - player_.x, y = k.at.y - player_.y, sx = m[0] * x + m[1] * y, sy = m[3] * x + m[4] * y;
        const double far = std::max(std::fabs(sx), std::fabs(sy));
        if (far <= kInside) continue;  // the game's own is there, or none
        if (far < 2 * kReach && icon_at(k.at)) continue;  // since the list was read
        for (MapQuad q : kind.look) {
            q.m[2] += float(kMapX + sx), q.m[5] += float(kMapY + sy);
            more.push_back(q);
        }
        marked_++;
    }
}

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

std::vector<uint64_t> MapIcons::pictures() const {
    std::vector<uint64_t> out;
    for (const auto& [k, q] : looks_) out.push_back(q.picture);
    for (const Area& a : before_)
        for (const auto& [k, q] : a.looks) out.push_back(q.picture);
    return out;
}

std::vector<std::string> MapIcons::report() const {
    std::vector<std::string> out;
    char s[320];
    std::snprintf(s, sizeof s, "player %.1f %.1f, turned %.3f %.3f, %d frames, %zu markers (%s, shift %.1f %.1f)", player_.x, player_.y, double(turn_[0]),
                  double(turn_[1]), frames_, markers_.size(), sure_ ? "sure" : "not sure", shift_.x, shift_.y);
    out.push_back(s);
    for (const MapQuad& q : raw_) {
        if (out.size() > 40) break;
        const double x = double(q.m[2]) - kMapX, y = double(q.m[5]) - kMapY;
        const double past = std::max(std::fabs(x) + (q.right - q.left) / 2, std::fabs(y) + (q.bottom - q.top) / 2) - kReach;
        if (is_told_ && q.icon) {
            std::snprintf(s, sizeof s, "the game's icon %06llx at %.1f %.1f, alpha %.2f%s%s, quest %d, radius %.1f", (unsigned long long)(key(q) & 0xffffff), x, y,
                          double(q.alpha), q.told ? "" : ", not told of", q.objective ? ", an objective" : "", q.quest, double(q.radius));
            out.push_back(s);
            continue;
        }
        if (q.icon && past < -kTogether) continue;  // simply there
        std::snprintf(s, sizeof s, "the game's %s %06llx at %.2f %.2f, %.1f x %.1f, edge %+.2f, alpha %.2f, turned %.3f %.3f", q.icon ? "icon" : is_circle(q) ? "circle" : "mark",
                      (unsigned long long)(key(q) & 0xffffff), x, y, double(q.right - q.left), double(q.bottom - q.top), past, double(q.alpha), double(q.m[0]), double(q.m[1]));
        out.push_back(s);
    }
    for (const Icon& i : icons_) {
        if (!i.area && !i.pins && !i.held && !i.guess) continue;
        if (out.size() > 80) break;
        const double x = i.at.x - player_.x, y = i.at.y - player_.y;
        std::snprintf(s, sizeof s, "known %06llx at %.1f %.1f (on the window %.1f %.1f)%s%s%s%s%s%s, missing %d, seen %d, %zu sights", (unsigned long long)(i.part & 0xffffff),
                      i.at.x, i.at.y, turn_[0] * x + turn_[1] * y, turn_[2] * x + turn_[3] * y, i.known ? "" : ", place unknown", i.guess ? ", a guess" : "",
                      i.area ? ", area" : "", i.held ? ", held" : "", i.pins ? ", pins" : "", i.sure ? ", sure" : "", i.missing, i.seen, i.sights.size());
        out.push_back(s);
    }
    return out;
}

void MapIcons::on_plane(double x, double y, double& to_x, double& to_y) const {
    const double a = turn_[0], b = turn_[1], c = turn_[2], d = turn_[3], det = a * d - b * c;
    to_x = player_.x + (det ? (d * x - b * y) / det : 0), to_y = player_.y + (det ? (a * y - c * x) / det : 0);
}

std::vector<uint64_t> MapIcons::kind_pictures() const {
    std::vector<uint64_t> out;
    if (marker_look_.picture) out.push_back(marker_look_.picture);
    for (const auto& [k, kind] : kinds_)
        for (const MapQuad& q : kind.look) out.push_back(q.picture);
    return out;
}

std::map<uint32_t, std::vector<MapQuad>> MapIcons::learned() const {
    std::map<uint32_t, std::vector<MapQuad>> out;
    for (const auto& [k, kind] : kinds_)
        if (agree_ && kind.shown()) out[k] = kind.look;
    return out;
}

void MapIcons::teach(const std::map<uint32_t, std::vector<MapQuad>>& looks) {
    for (const auto& [k, look] : looks)
        if (Kind& kind = kinds_[k]; kind.look.empty()) kind.look = look, kind.taught = true;
}

std::vector<MapQuad> MapIcons::rest(const std::vector<MapQuad>& maps) const {
    std::vector<std::pair<double, MapQuad>> found;
    for (const auto& [k, look] : looks_) {
        const uint64_t part = k;
        if (maps.empty() || std::any_of(maps.begin(), maps.end(), [&](const MapQuad& q) { return key(q) == part && q.picture; })) continue;
        MapQuad q = look;
        const float* m = maps.front().m;
        const Place at = pieces_.at(k);
        const double x = at.x - player_.x, y = at.y - player_.y;
        q.m[0] = m[0], q.m[1] = m[1], q.m[3] = m[3], q.m[4] = m[4];
        q.m[2] = float(kMapX + m[0] * x + m[1] * y), q.m[5] = float(kMapY + m[3] * x + m[4] * y);
        found.push_back({std::hypot(x + (q.left + q.right) / 2, y + (q.top + q.bottom) / 2), q});
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<MapQuad> out;
    for (size_t n = 0; n < found.size() && n < kMostRest; n++) out.push_back(found[n].second);
    return out;
}

std::vector<MapIcons::Known> MapIcons::known() const {
    std::vector<Known> out;
    for (const Icon& i : icons_)
        if (i.known) out.push_back({i.at.x, i.at.y, i.part, i.area, i.held, i.area ? i.drawn : !i.missing});
    return out;
}

// The map's pieces on the plane, and where the player is on it. False when they say nothing.
bool MapIcons::find_player(const std::vector<MapQuad>& maps, const std::vector<MapQuad>& marks) {
    if (maps.empty()) return false;
    // The pieces of a map differ in where they are only.
    const MapQuad& any = maps.front();
    const double a = any.m[0], b = any.m[1], c = any.m[3], d = any.m[4], det = a * d - b * c;
    if (std::fabs(det) < 1e-6) return false;
    const auto on_plane = [&](double x, double y) { return Place{(d * x - b * y) / det, (a * y - c * x) / det}; };
    const auto usable = [&](const MapQuad& q) {
        return key(q) && std::fabs(q.m[0] - a) + std::fabs(q.m[1] - b) + std::fabs(q.m[3] - c) + std::fabs(q.m[4] - d) < 1e-4;
    };
    // Pieces that look the same may be at several places, and the game may have a piece's old picture for a moment: the
    // place that most of them say, and of two such the one nearer to the last.
    const MapQuad* known = nullptr;
    const auto player_by = [&](const MapQuad& q) {
        const Place at = pieces_.at(key(q)), p = on_plane(kMapX - double(q.m[2]), kMapY - double(q.m[5]));
        return Place{at.x + p.x, at.y + p.y};
    };
    int most = 0;
    double nearest_known = 0;
    for (const MapQuad& q : maps) {
        if (!usable(q) || !pieces_.count(key(q))) continue;
        const Place p = player_by(q);
        const double away = std::hypot(p.x - player_.x, p.y - player_.y);
        int agree = 0;
        for (const MapQuad& o : maps)
            if (usable(o) && pieces_.count(key(o)))
                if (const Place r = player_by(o); std::hypot(r.x - p.x, r.y - p.y) < kSamePlace) agree++;
        if (agree > most || (agree == most && away < nearest_known - kSamePlace)) known = &q, most = agree, nearest_known = away;
    }
    if (!known) {  // another area, or its pictures are on the way
        const auto first = std::find_if(maps.begin(), maps.end(), usable);
        clear();
        if (first == maps.end()) return false;
        known = &*first;
        for (size_t n = before_.size(); n-- > 0 && pieces_.empty();)  // one from before?
            for (const MapQuad& q : maps) {
                if (!usable(q) || !before_[n].pieces.count(key(q))) continue;
                Area area = std::move(before_[n]);
                before_.erase(before_.begin() + ptrdiff_t(n));
                pieces_ = std::move(area.pieces), looks_ = std::move(area.looks), icons_ = std::move(area.icons);
                known = &q;
                break;
            }
        pieces_.try_emplace(key(*known));
    }
    const Place base = pieces_[key(*known)];
    for (const MapQuad& q : maps) {
        if (!usable(q) || pieces_.count(key(q))) continue;
        const Place p = on_plane(double(q.m[2]) - known->m[2], double(q.m[5]) - known->m[5]);
        pieces_[key(q)] = {base.x + p.x, base.y + p.y};
    }
    Place player = on_plane(kMapX - double(known->m[2]), kMapY - double(known->m[5]));
    player.x += base.x, player.y += base.y;
    player_ = player;
    turn_[0] = any.m[0], turn_[1] = any.m[1], turn_[2] = any.m[3], turn_[3] = any.m[4];
    raw_ = marks;
    drawn_.clear();
    for (const MapQuad& q : maps) {
        if (!usable(q)) continue;
        drawn_.insert(key(q));
        const Place p = player_by(q);
        Seen& s = seen_[key(q)];
        (std::hypot(p.x - player.x, p.y - player.y) < kSamePlace ? s.right : s.wrong)++;
    }
    for (const MapQuad& q : maps) {
        if (!usable(q) || !q.picture) continue;
        const Place at = pieces_[key(q)];
        std::erase_if(looks_, [&](const auto& l) {  // the same ground with another picture
            const Place p = pieces_[l.first];
            return l.first != key(q) && std::hypot(p.x + l.second.left - at.x - q.left, p.y + l.second.top - at.y - q.top) < kSamePlace &&
                   std::hypot(p.x + l.second.right - at.x - q.right, p.y + l.second.bottom - at.y - q.bottom) < kSamePlace;
        });
        looks_[key(q)] = q;
    }
    if (++joins_ % 16 == 0) join();
    while (looks_.size() > kMostPieces)
        looks_.erase(std::max_element(looks_.begin(), looks_.end(), [&](const auto& a, const auto& b) {
            const Place p = pieces_[a.first], o = pieces_[b.first];
            return std::hypot(p.x - player.x, p.y - player.y) < std::hypot(o.x - player.x, o.y - player.y);
        }));
    return true;
}

void MapIcons::place_told(const std::vector<MapQuad>& maps, std::vector<MapQuad>& marks, size_t listed) {
    held_ = found_ = areas_ = near_ = kept_ = 0;
    if (!find_player(maps, marks)) return;
    icons_.clear(), edges_.clear();
    is_told_ = true;
    const double a = turn_[0], b = turn_[1], c = turn_[2], d = turn_[3], det = a * d - b * c;
    const auto on_plane = [&](const MapQuad& q) {
        const double x = double(q.m[2]) - kMapX, y = double(q.m[5]) - kMapY;
        return std::pair{player_.x + (d * x - b * y) / det, player_.y + (a * y - c * x) / det};
    };
    // The game fades its icons ahead of the map when its minimap goes, as when the player stands still. The last ones are
    // what stays on the map until it is back, so they are as strong as the strongest of them should be.
    bool any = false;
    float strongest = 0;
    for (const MapQuad& q : marks)
        if (q.told) any = true, strongest = std::max(strongest, q.alpha);
    if (any) faded_ = strongest;
    if (any && strongest < 0.004f) {  // nothing of them to be seen: those from before
        any = false;
    } else if (any) {
        for (MapQuad& q : marks)
            if (q.told) q.alpha = std::min(1.0f, q.alpha / strongest);
    }
    std::erase_if(marks, [&](const MapQuad& q) {
        if (q.marker && q.picture) marker_look_ = q, marker_look_.m[2] = marker_look_.m[5] = 0, marker_look_.alpha = 1;
        return q.marker;
    });
    if (!any && listed) {
        std::erase_if(marks, [](const MapQuad& q) { return q.icon; });
        for (size_t k = 0; k < told_.size(); k++) {
            float x, y;
            from_player(told_at_[k].first, told_at_[k].second, x, y);
            marks.push_back(told_[k]);
            marks.back().m[2] = kMapX + x, marks.back().m[5] = kMapY + y, kept_++;
        }
    } else {
        told_.clear(), told_at_.clear();
        for (const MapQuad& q : marks)
            if (q.icon) told_.push_back(q), told_at_.push_back(on_plane(q));
    }
    objectives_.clear();
    std::vector<MapQuad> circles;
    for (MapQuad& q : marks) {
        if (!q.icon || !q.objective) continue;
        const auto at = on_plane(q);
        objectives_.push_back({at.first, at.second, q.radius / std::sqrt(std::fabs(det)), q.quest});
        q.show = q.radius > 0 ? MapQuad::kFarArea : MapQuad::kFar;
        held_++, found_++;
        if (!(q.radius > 0)) continue;
        areas_++;
        const bool drawn = std::any_of(marks.begin(), marks.end(), [&](const MapQuad& o) {
            return is_circle(o) && o.picture && std::hypot(o.m[2] - q.m[2], o.m[5] - q.m[5]) < kAt;
        });
        near_ += drawn;
        if (drawn) continue;
        MapQuad o;  // one of our own where the game has none
        o.icon = true, o.show = MapQuad::kArea;
        const float m[6] = {1, 0, q.m[2], 0, 1, q.m[5]};
        std::copy(m, m + 6, o.m);
        o.right = o.bottom = q.radius, o.left = o.top = -q.radius;
        circles.push_back(o);
    }
    marks.insert(marks.begin(), circles.begin(), circles.end());
    // Over everything else.
    std::stable_partition(marks.begin(), marks.end(), [](const MapQuad& q) { return q.show != MapQuad::kFar && q.show != MapQuad::kFarArea; });
    frames_++;
}

void MapIcons::place(const std::vector<MapQuad>& maps, std::vector<MapQuad>& marks) {
    held_ = found_ = areas_ = near_ = kept_ = 0;
    if (!find_player(maps, marks)) return;
    is_told_ = false, told_.clear(), told_at_.clear();
    const Place player = player_;
    const MapQuad& any = maps.front();
    const double a = any.m[0], b = any.m[1], c = any.m[3], d = any.m[4], det = a * d - b * c;
    const auto on_plane = [&](double x, double y) { return Place{(d * x - b * y) / det, (a * y - c * x) / det}; };
    const auto on_screen = [&](double x, double y) { return Place{a * x + b * y, c * x + d * y}; };

    // The icons of the frames before, where the game would have them now.
    const auto from_player = [&](const Place& at) { return on_screen(at.x - player.x, at.y - player.y); };
    const auto expect = [&](const Icon& i) {
        Place p = i.known ? from_player(i.at) : on_screen(i.way.x, i.way.y);
        const double far = std::max(std::fabs(p.x), std::fabs(p.y)), in = kReach - i.half;
        if ((far > in && (i.pins || !i.part)) || !i.known) p.x *= in / far, p.y *= in / far;
        return p;
    };

    // The circles that the game draws, several quads at one place: areas.
    for (Icon& i : icons_) i.drawn = false;
    for (const MapQuad& q : marks) {
        if (!is_circle(q)) continue;
        const Place p{double(q.m[2]) - kMapX, double(q.m[5]) - kMapY}, way = on_plane(p.x, p.y);
        const Place at{player.x + way.x, player.y + way.y};
        const double in = std::min(1.0, kReach / std::max({std::fabs(p.x), std::fabs(p.y), 1.0}));
        Icon* same = nullptr;
        double nearest = 1e9;
        for (Icon& i : icons_) {
            const Place s = from_player(i.at), e = expect(i);
            const double apart = i.known ? std::hypot(s.x - p.x, s.y - p.y) : std::hypot(e.x - p.x * in, e.y - p.y * in);
            // One that was only known as an icon, from its directions, may be some way off.
            if (apart < (i.area ? kAt : 2 * kAt) && apart < nearest) same = &i, nearest = apart;
        }
        if (!same) same = &icons_.emplace_back();
        if (!same->drawn) same->circle.clear();
        same->drawn = same->area = same->known = true;
        same->at = at, same->way = way, same->missing = 0;
        same->sights.clear();
        MapQuad flat = q;
        const Place u = on_plane(q.m[0], q.m[3]), v = on_plane(q.m[1], q.m[4]);
        const float m[6] = {float(u.x), float(v.x), 0, float(u.y), float(v.y), 0};
        std::copy(m, m + 6, flat.m);
        same->circle.push_back(flat);
        const double round = kRing * kCircle * std::hypot(double(q.m[0]), double(q.m[3]));
        same->within = std::hypot(p.x, p.y) < round * (same->within ? 1.05 : 0.95);
    }
    for (Icon& i : icons_) i.within &= i.drawn;

    // An icon that was only near an area for a moment is not that area's: somebody passing by.
    for (Icon& i : icons_)
        if (i.area && i.part && i.own < kOwn && !i.here) i.part = 0, i.own = 0, i.pins = i.sure = i.guess = false, i.look.clear();

    for (Icon& i : icons_) i.here = false;

    std::vector<Place> expected;
    for (const Icon& i : icons_) expected.push_back(expect(i));
    std::vector<bool> taken(icons_.size());
    std::vector<size_t> same;  // for each of `marks`
    // Those that the square holds touch its edge. Some do not quite, as the middle of their quad is not their place: how far
    // from it they are held changes as the map turns. A kind is one of those once one of it went along the edge like that.
    std::vector<bool> holds;
    std::vector<Edge> edges;
    for (const MapQuad& q : marks) {
        if (!q.icon) {
            holds.push_back(false);
            continue;
        }
        const double x = double(q.m[2]) - kMapX, y = double(q.m[5]) - kMapY;
        const double ax = std::fabs(x) + (q.right - q.left) / 2, ay = std::fabs(y) + (q.bottom - q.top) / 2;
        const Edge e{key(q), std::max(ax, ay) - kReach, ax > ay ? y : x, ax > ay ? (x < 0 ? 0 : 1) : (y < 0 ? 2 : 3), 0};
        bool held = std::fabs(e.past) < 0.05;
        if (std::fabs(e.past) < kOffset) {
            edges.push_back(e);
            int& run = edges.back().same;
            for (const Edge& o : edges_) {
                if (o.part != e.part || o.side != e.side) continue;
                const double past = std::fabs(o.past - e.past), along = std::fabs(o.along - e.along);
                if (along <= 0.1 && past < 0.02) run = std::max(run, o.same);  // nobody moves
                else if (along > 0.1 && along < 20 && past < 0.15 && past < along / 5) run = std::max(run, o.same + 1);
            }
            const auto known = held_at_.find(e.part);
            if (known != held_at_.end()) known->second = std::max(known->second, std::fabs(e.past));
            else if (!held && (run >= 4 || std::any_of(icons_.begin(), icons_.end(), [&](const Icon& i) {  // or an area's own, there
                         const Place there = from_player(i.at), edge = expect(i);
                         return i.drawn && i.part == e.part && i.own >= kOwn && std::hypot(edge.x - x, edge.y - y) < kHeld && std::hypot(there.x - x, there.y - y) > kHeld;
                     }))) held_at_[e.part] = std::fabs(e.past);
            held |= held_at_.count(e.part) != 0;
        }
        holds.push_back(held);
    }
    edges_ = std::move(edges);
    for (const MapQuad& q : marks) {
        size_t best = icons_.size();
        double nearest = kWander;
        for (size_t k = 0; k < taken.size() && q.icon; k++)  // an area without an icon: where one of this size would be
            if (Icon& i = icons_[k]; i.area && !i.part) i.half = std::max(q.right - q.left, q.bottom - q.top) / 2, expected[k] = expect(i);
        for (size_t k = 0; k < taken.size() && q.icon; k++) {
            // One that is not held is where it is: never that of an area elsewhere.
            const Icon& i = icons_[k];
            const bool held = holds[same.size()];
            if (i.area && !held && i.own < kOwn) continue;  // the game shows an area's icon at the edge first
            const Place there = i.area && !held ? from_player(i.at) : expected[k];
            const double apart = std::hypot(there.x + kMapX - q.m[2], there.y + kMapY - q.m[5]) + (icons_[k].guess ? 6 : 0);  // rather another
            const bool wanders = icons_[k].moves && icons_[k].missing;
            const double most = i.area && (i.drawn || !i.part) ? kMine : wanders ? kWander : icons_[k].pins || !icons_[k].part || !icons_[k].known ? kSame : kNear;
            const bool kind = icons_[k].part == key(q) || !icons_[k].part;  // none: no icon until now
            if (!taken[k] && kind && apart < most && apart < nearest) best = k, nearest = apart;
        }
        // One held where an area without an icon would have its own is that, though it was there before the circle was.
        if (best < taken.size() && holds[same.size()] && !icons_[best].area) {
            Icon& before = icons_[best];
            for (size_t k = 0; k < taken.size(); k++) {
                Icon& i = icons_[k];
                if (taken[k] || !i.area || i.part || std::hypot(expected[k].x + kMapX - q.m[2], expected[k].y + kMapY - q.m[5]) >= kMine) continue;
                const Place apart = on_screen(before.at.x - i.at.x, before.at.y - i.at.y);
                if (before.known && !before.guess && (before.own < kOwn || std::hypot(apart.x, apart.y) >= 2 * kAt)) continue;
                i.own = before.own, before.twice = taken[best] = true;
                best = k;
                break;
            }
        }
        if (best < taken.size()) taken[best] = true;
        same.push_back(best);
    }
    for (size_t n = 0; n < marks.size(); n++) {
        MapQuad& q = marks[n];
        if (!q.icon) continue;
        const double x = double(q.m[2]) - kMapX, y = double(q.m[5]) - kMapY, length = std::hypot(x, y);
        const double half = std::max(q.right - q.left, q.bottom - q.top) / 2;
        bool held = holds[n];
        const bool fresh = same[n] == taken.size();
        if (fresh) icons_.emplace_back().part = key(q);
        Icon& icon = fresh ? icons_.back() : icons_[same[n]];
        icon.part = key(q);
        const Place way = on_plane(x, y);
        icon.missing = 0, icon.way = way, icon.half = half, icon.seen++;
        icon.here = true;
        if (held) icon.own++, icon.sign = q;
        if (!held && !icon.moves) {  // one that goes along the edge while the player walks is held there
            const double past = std::max(std::fabs(x) + (q.right - q.left) / 2, std::fabs(y) + (q.bottom - q.top) / 2) - kReach;
            const Place at{player.x + way.x, player.y + way.y};
            if (icon.known && (icon.area || (icon.held && !icon.guess))) icon.rest = icon.at;
            else if (std::fabs(past) >= kOffset || icon.seen == 1 || icon.held) icon.rest = at;
            const Place moved = on_screen(at.x - icon.rest.x, at.y - icon.rest.y);
            if (std::fabs(past) < kOffset && std::hypot(moved.x, moved.y) > kSlid) {
                held_at_.try_emplace(key(q), std::fabs(past)), held = true;
                icon.at = icon.rest, icon.known = icon.known && !icon.guess, icon.guess = false;
            }
        }
        icon.held = held;
        if (!held) {
            icon.at = {player.x + way.x, player.y + way.y}, icon.known = true;
            icon.guess = std::fabs(std::max(std::fabs(x) + (q.right - q.left) / 2, std::fabs(y) + (q.bottom - q.top) / 2) - kReach) < kTogether && (icon.look.empty() || icon.guess);  // may be held
            icon.sights.clear(), icon.pins &= icon.sure;
            if (icon.seen == 1) icon.first = icon.at;
            const Place moved = on_screen(icon.at.x - icon.first.x, icon.at.y - icon.first.y);
            icon.moves |= std::hypot(moved.x, moved.y) > kStray;
            if (!icon.look.empty()) q.alpha = std::max(q.alpha, icon.look[0].alpha);
            icon.look.assign(1, q);
            continue;
        }
        held_++;
        // Its place is not known, but one with the same picture is on record that the square would hold just here: seen
        // in the window before, or on the game's list.
        if (!icon.known || icon.guess) {
            double nearest = kHeld;
            const auto here = [&](const Place& at, double dx, double dy) {
                Place s = from_player(at);
                s.x += dx, s.y += dy;
                const double far = std::max(std::fabs(s.x), std::fabs(s.y)), in = kReach - half;
                const double apart = far > in ? std::hypot(s.x * in / far - x, s.y * in / far - y) : nearest;
                if (apart >= nearest) return false;
                nearest = apart;
                return true;
            };
            Icon* other = nullptr;
            Place at;
            for (size_t k = 0; k < taken.size(); k++) {
                Icon& o = icons_[k];
                if (&o != &icon && !taken[k] && !o.area && !o.twice && o.known && !o.guess && o.part == key(q) && here(o.at, 0, 0)) other = &o, at = o.at;
            }
            const auto taken_by = [&](const Place& p) {
                return std::any_of(icons_.begin(), icons_.end(), [&](const Icon& o) {
                    return &o != &icon && !o.twice && o.known && !o.guess && !o.missing && !o.area && o.part == key(q) && std::hypot(o.at.x - p.x, o.at.y - p.y) < kCovers;
                });
            };
            for (const Marker& k : markers_) {
                const auto kind = kinds_.find(k.kind);
                if (kind == kinds_.end() || !kind->second.shown() || taken_by(k.at)) continue;
                for (const MapQuad& l : kind->second.look)
                    if (key(l) == key(q) && here(k.at, l.m[2], l.m[5])) {
                        const Place by = on_plane(l.m[2], l.m[5]);
                        other = nullptr, at = {k.at.x + by.x, k.at.y + by.y};
                    }
            }
            if (nearest < kHeld) {
                icon.at = at, icon.known = icon.sure = true, icon.guess = false, icon.sights.clear();
                if (other) other->twice = true;
            }
        }
        if (icon.known) {  // held when its place is not at the edge
            const Place s = from_player(icon.at);
            const double there = std::max(std::fabs(s.x) + (q.right - q.left) / 2, std::fabs(s.y) + (q.bottom - q.top) / 2);
            icon.sure |= std::fabs(there - kReach) > kSure;
        }
        const double norm = std::hypot(way.x, way.y);
        const Sight sight{player, {way.x / norm, way.y / norm}};
        const auto off = [&](const Place& at) {
            const double tx = at.x - player.x, ty = at.y - player.y;
            return std::fabs(std::atan2(sight.way.x * ty - sight.way.y * tx, sight.way.x * tx + sight.way.y * ty));
        };
        if (icon.known && off(icon.at) > kMoved) {  // it moves
            const double distance = std::hypot(icon.at.x - player.x, icon.at.y - player.y);
            icon.at = {player.x + sight.way.x * distance, player.y + sight.way.y * distance};
            icon.sights.clear();
        }
        const auto step = [&](const Place& from) {
            const Place s = on_screen(player.x - from.x, player.y - from.y);
            return std::hypot(s.x, s.y);
        };
        if (!icon.area && (icon.sights.empty() || step(icon.sights.back().from) > kStep)) {
            icon.sights.push_back(sight);
            if (icon.sights.size() > kSights) icon.sights.erase(icon.sights.begin());
            if (cross(icon)) icon.known = true, icon.guess = false;
            else if (icon.sights.size() == kSights) icon.sights.erase(icon.sights.begin(), icon.sights.begin() + kSights / 2);
        }
        icon.sure |= icon.sights.size() >= 3;  // or when it stays there while the player walks
        icon.pins = icon.sure || !icon.known;
        // In the first frames it may be one that is only passing the square's edge.
        if (!icon.known && icon.seen < 4) continue;
        double distance = kUnknown;
        if (icon.known) {
            const Place s = from_player(icon.at);
            distance = std::max(length, std::hypot(s.x, s.y));
            found_++;
        }
        q.m[2] = float(kMapX + x / length * distance), q.m[5] = float(kMapY + y / length * distance);
        if (icon.area) {  // in its middle, wherever the square had it
            const Place s = from_player(icon.at);
            q.m[2] = float(kMapX + s.x), q.m[5] = float(kMapY + s.y);
        }
        q.show = icon.area && icon.within ? MapQuad::kFarArea : MapQuad::kFar;
    }
    frames_++;
    look_at_markers(marks, any.m);

    for (size_t k = 0; k < taken.size(); k++) {
        Icon& i = icons_[k];
        if (taken[k] || i.drawn) continue;
        if (i.area && i.own < kOwn) {  // without an icon it says nothing while it is far away
            const Place s = from_player(i.at);
            if (std::hypot(s.x, s.y) >= kRound) continue;
        }
        i.missing++;
        if (!i.area && !i.pins) {
            const Place s = from_player(i.at);
            // Done, picked up, gone: when it has not been there for a while, all of it well inside the window. A frame
            // or two without it say nothing: the icons go before the map when the minimap fades.
            if (std::max(std::fabs(s.x), std::fabs(s.y)) >= kInside) i.missing = 1;
        }
        if (!i.area) continue;
        // The objective is done when an area has no circle although it is near, or no icon far away.
        const Place s = from_player(i.at);
        const double far = std::max(std::fabs(s.x), std::fabs(s.y));
        if (far < kReach - 5) i.missing += kGone / kDone - 1;
        else if (far < kReach + 5) i.missing = 0;
    }
    std::erase_if(icons_, [&](const Icon& i) {
        gone_ += !i.area && !i.pins && i.missing > kSeen;
        if (i.twice || (i.guess && i.missing && held_at_.count(i.part))) return true;
        return i.missing > (i.area ? kGone : i.pins ? kForget : kSeen);
    });
    for (size_t k = 0; icons_.size() > kMostIcons && k < icons_.size();) {  // the oldest that are not there now
        if (icons_[k].missing && !icons_[k].area && !icons_[k].pins) icons_.erase(icons_.begin() + ptrdiff_t(k)), dropped_++;
        else k++;
    }

    std::vector<MapQuad> more, signs;
    add_markers(more, any.m);
    for (const Icon& i : icons_) {
        if (!i.area && !i.pins && i.missing && !i.look.empty()) {
            const Place s = from_player(i.at);
            MapQuad q = i.look[0];
            q.m[2] = float(kMapX + s.x), q.m[5] = float(kMapY + s.y);
            more.push_back(q), kept_++;
        }
        if (!i.area) continue;
        areas_++, near_ += i.drawn;
        const Place s = from_player(i.at);
        const float x = float(kMapX + s.x), y = float(kMapY + s.y);
        if (i.own >= kOwn && !i.here && !i.within) {  // the game has it only while the middle is outside its small square
            signs.push_back(i.sign);
            signs.back().m[2] = x, signs.back().m[5] = y, signs.back().show = MapQuad::kFar;
        }
        bool pictures = false;
        for (const MapQuad& flat : i.circle) {
            pictures |= flat.picture != 0;
            if (i.drawn) continue;
            MapQuad q = flat;
            const Place u = on_screen(flat.m[0], flat.m[3]), v = on_screen(flat.m[1], flat.m[4]);
            const float m[6] = {float(u.x), float(v.x), x, float(u.y), float(v.y), y};
            std::copy(m, m + 6, q.m);
            more.push_back(q);
        }
        if (pictures || i.circle.empty()) continue;
        MapQuad q;  // one of our own until the game's pictures are there
        q.icon = true, q.show = MapQuad::kArea;
        const float m[6] = {1, 0, x, 0, 1, y};
        std::copy(m, m + 6, q.m);
        const Place u = on_screen(i.circle[0].m[0], i.circle[0].m[3]);
        q.right = q.bottom = kRing * kCircle * float(std::hypot(u.x, u.y));
        q.left = q.top = -q.right;
        more.push_back(q);
    }
    more.insert(more.end(), signs.begin(), signs.end());  // over the circles
    marks.insert(marks.begin(), more.begin(), more.end());
}

}  // namespace nier::live
