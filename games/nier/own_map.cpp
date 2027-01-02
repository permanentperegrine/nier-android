#include "own_map.h"

#include <algorithm>
#include <cmath>

namespace nier::live {

namespace {

constexpr uint64_t kMs = 1'000'000;
constexpr float kTurn = 6.2831853f, kDegree = kTurn / 360;

float difference(float a, float b) { return std::remainder(a - b, kTurn); }

// The camera's direction as the angle of a map that has it pointing up (measured on a recording: 0.5 degrees).
float camera_angle(const float* view) { return std::atan2(view[0], -view[2]); }
float map_angle(const MapQuad& q) { return std::atan2(q.m[1], q.m[0]); }

// An icon has its corners where it is on the screen: around its own middle instead, as the marks are. False when it is
// not in the minimap's window (the same draw may be used for something else).
bool place_icon(MapQuad& q) {
    const float u = (q.left + q.right) / 2, v = (q.top + q.bottom) / 2;
    q.m[2] += q.m[0] * u + q.m[1] * v, q.m[5] += q.m[3] * u + q.m[4] * v;
    q.left -= u, q.right -= u, q.top -= v, q.bottom -= v;
    q.m[2] += q.move_x, q.m[5] += q.move_y;
    return q.told || (std::fabs(q.m[2] - kMapX) <= kMapSide / 2 + 12 && std::fabs(q.m[5] - kMapY) <= kMapSide / 2 + 12);
}

// The player's mark is drawn 8 of its units ahead of where they are. It is the first mark, and wider than high.
bool player_of(const std::vector<MapQuad>& marks, float& x, float& y) {
    for (const MapQuad& q : marks)
        if (!q.icon && std::fabs(q.left + 25) < 1 && std::fabs(q.top + 17) < 1) {
            x = q.m[2] - 8 * q.m[0], y = q.m[5] - 8 * q.m[3];
            return true;
        }
    return false;
}

}  // namespace

// Whether the map turns with the camera. Known once the camera has turned some way: the map has by as much, or not.
// Until then: they are a number of right angles apart (none in the city, one in the open world). The map can be a frame
// behind the camera, some degrees in a quick turn, so what is in between changes nothing.
void OwnMap::learn(float map, float camera, bool elsewhere) {
    if (elsewhere) decided_ = anchored_ = false;
    if (!decided_) follows_ = std::fabs(std::remainder(map - camera, kTurn / 4)) < 3 * kDegree;
    if (!anchored_) {
        anchored_ = true, anchor_map_ = map, anchor_camera_ = camera;
        return;
    }
    const float turned = difference(camera, anchor_camera_), with = difference(map, anchor_map_);
    if (std::fabs(turned) < 25 * kDegree) return;
    const float off = std::fabs(difference(with, turned));
    if (off < 10 * kDegree) decided_ = follows_ = true;
    else if (off > 0.6f * std::fabs(turned)) decided_ = true, follows_ = false;
    anchor_map_ = map, anchor_camera_ = camera;
}

// The camera's way since the game's last map. Jumps are cuts, of a film or to another place, and count from there anew.
void OwnMap::travel(const float* view) {
    float at[3];
    for (int k = 0; k < 3; k++) at[k] = -(view[k] * view[3] + view[4 + k] * view[7] + view[8 + k] * view[11]);
    const auto apart = [&](const float* from) { return std::hypot(at[0] - from[0], at[1] - from[1], at[2] - from[2]); };
    if (live_ || !tracked_ || apart(last_) > 5) std::copy(at, at + 3, from_);
    tracked_ = true;
    std::copy(at, at + 3, last_);
    if (!live_ && !maps_.empty() && apart(from_) > kAway) leave();
}

void OwnMap::leave() {
    maps_.clear(), marks_.clear(), icons_.clear();
    decided_ = anchored_ = false;
}

void OwnMap::take(const std::vector<MapQuad>& quads, const float* view, uint64_t now_ns, bool border, int listed) {
    if (view) camera_ = camera_angle(view);
    const bool camera = view || has_camera_;
    has_camera_ = camera;

    std::vector<MapQuad> maps, marks;
    bool bare = false;
    float bare_fade = 1;
    for (MapQuad q : quads) {
        if (q.icon) {
            if (place_icon(q)) marks.push_back(q);
            continue;
        }
        // Without a map the game fills the window with a plain picture: also as soon as its minimap begins to go.
        if (q.texture_width <= 16 && q.texture_height <= 16) bare = true, bare_fade = std::min(bare_fade, q.fade);
        else if (is_map(q)) maps.push_back(q);  // the open world's pieces without a picture are bare as well
        else marks.push_back(q);
    }
    live_ = !maps.empty();
    if (view) travel(view);
    if (live_) {
        // None of the pieces from before: another place. (0: its picture is not made yet.)
        const bool elsewhere = std::none_of(maps.begin(), maps.end(), [&](const MapQuad& q) {
            return !q.picture || std::any_of(maps_.begin(), maps_.end(), [&](const MapQuad& o) { return o.picture == q.picture; });
        });
        // Some marks are never opaque; what they have from the whole minimap's fading is left out.
        const float fade = maps.front().fade;
        for (MapQuad& q : marks)
            if (fade > 0.01f) q.alpha = std::min(1.0f, q.alpha * q.fade / fade);
        maps_ = std::move(maps), marks_ = std::move(marks);
        if (listed >= 0) icons_.place_told(maps_, marks_, size_t(listed));
        else icons_.place(maps_, marks_);
        auto rest = icons_.rest(maps_);  // below the game's
        maps_.insert(maps_.begin(), rest.begin(), rest.end());
        if (!player_of(marks_, player_x_, player_y_)) player_x_ = kMapX, player_y_ = kMapY;
        taken_camera_ = camera_, bare_since_ = 0;
        if (camera) learn(map_angle(maps_.front()), camera_, elsewhere);
        return;
    }
    // There for a while without one, and not going: a place that has no map.
    const bool full = border && bare && bare_fade > 0.99f;
    if (!full) {
        bare_since_ = 0;
    } else if (!bare_since_) {
        bare_since_ = now_ns;
    } else if (now_ns - bare_since_ > 1500 * kMs) {
        leave();
    }
}

// How far a kept map has turned since the game last drew it.
float OwnMap::turned() const { return follows_ && !live_ ? difference(camera_, taken_camera_) : 0; }

void OwnMap::place(double x, double y, float& to_x, float& to_y) const {
    float dx, dy;
    icons_.from_player(x, y, dx, dy);
    dx += kMapX - player_x_, dy += kMapY - player_y_;
    const float c = std::cos(turned()), s = std::sin(turned());
    to_x = c * dx + s * dy + player_x_ - kMapX, to_y = c * dy - s * dx + player_y_ - kMapY;
}

void OwnMap::unplace(float x, float y, double& to_x, double& to_y) const {
    const float c = std::cos(turned()), s = std::sin(turned());
    const float ox = x - (player_x_ - kMapX), oy = y - (player_y_ - kMapY);
    const float dx = c * ox - s * oy, dy = s * ox + c * oy;
    icons_.on_plane(double(dx) + player_x_ - kMapX, double(dy) + player_y_ - kMapY, to_x, to_y);
}

std::vector<MapQuad> OwnMap::now() const {
    std::vector<MapQuad> out = maps_;
    out.insert(out.end(), marks_.begin(), marks_.end());
    const float turn = turned();
    const float c = std::cos(turn), s = std::sin(turn);
    for (MapQuad& q : out) {
        const float x = q.m[2] - player_x_, y = q.m[5] - player_y_;
        const float m[6] = {c * q.m[0] + s * q.m[3], c * q.m[1] + s * q.m[4], c * x + s * y + player_x_ - kMapX,
                            c * q.m[3] - s * q.m[0], c * q.m[4] - s * q.m[1], c * y - s * x + player_y_ - kMapY};
        if (q.icon) q.m[2] = m[2], q.m[5] = m[5];
        else std::copy(m, m + 6, q.m);
    }
    return out;
}

bool same_map_picture(const std::vector<MapQuad>& a, const std::vector<MapQuad>& b) {
    constexpr float kMoved = 0.02f;  // of the map's units; the panel has some 5 pixels for one, more when it is zoomed in
    if (a.size() != b.size()) return false;
    for (size_t k = 0; k < a.size(); k++) {
        const MapQuad &p = a[k], &q = b[k];
        if (p.picture != q.picture || p.part != q.part || p.show != q.show || p.left != q.left || p.top != q.top || p.right != q.right ||
            p.bottom != q.bottom || std::fabs(p.alpha - q.alpha) > 0.004f) return false;
        for (const float u : {p.left, p.right})
            for (const float v : {p.top, p.bottom})
                for (int r = 0; r < 6; r += 3)
                    if (!(std::fabs((p.m[r] - q.m[r]) * u + (p.m[r + 1] - q.m[r + 1]) * v + p.m[r + 2] - q.m[r + 2]) < kMoved)) return false;
    }
    return true;
}

}  // namespace nier::live
