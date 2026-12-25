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
    return std::fabs(q.m[2] - kMapX) <= kMapSide / 2 + 12 && std::fabs(q.m[5] - kMapY) <= kMapSide / 2 + 12;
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

// Whether the map turns with the camera: they agree, or have kept the same angle between them while the camera turned.
void OwnMap::learn(float map, float camera, uint64_t now_ns) {
    if (!angles_.empty() && now_ns - angles_.back().at < 100 * kMs) return;
    angles_.push_back({now_ns, map, camera});
    while (angles_.size() > 60) angles_.pop_front();
    if (std::fabs(difference(map, camera)) < 3 * kDegree) {
        follows_ = true;
        return;
    }
    float turned = 0, off = 0;
    for (const Angles& a : angles_) {
        turned = std::max(turned, std::fabs(difference(a.camera, camera)));
        off = std::max(off, std::fabs(difference(a.map - a.camera, map - camera)));
    }
    follows_ = turned > 15 * kDegree && off < 3 * kDegree;
}

void OwnMap::take(const std::vector<MapQuad>& quads, const float* view, uint64_t now_ns) {
    if (view) camera_ = camera_angle(view);
    const bool camera = view || has_camera_;
    has_camera_ = camera;

    std::vector<MapQuad> maps, marks;
    bool bare = false;
    for (MapQuad q : quads) {
        if (q.icon) {
            if (place_icon(q)) marks.push_back(q);
            continue;
        }
        // Without a map the game fills the window with a plain picture: also as soon as its minimap begins to go.
        if (q.texture_width <= 16 && q.texture_height <= 16) bare = true;
        else if (is_map(q)) maps.push_back(q);
        else marks.push_back(q);
    }
    live_ = !maps.empty();
    if (live_) {
        maps_ = std::move(maps), marks_ = std::move(marks);
        if (!player_of(marks_, player_x_, player_y_)) player_x_ = kMapX, player_y_ = kMapY;
        taken_camera_ = camera_, bare_since_ = 0;
        if (camera) learn(map_angle(maps_.front()), camera_, now_ns);
        return;
    }
    // There for a while without one, and not going: a place that has no map.
    const bool full = bare && std::all_of(quads.begin(), quads.end(), [](const MapQuad& q) { return q.fade > 0.99f; });
    if (!full) {
        bare_since_ = 0;
    } else if (!bare_since_) {
        bare_since_ = now_ns;
    } else if (now_ns - bare_since_ > 1500 * kMs) {
        maps_.clear(), marks_ = std::move(marks), angles_.clear();
        taken_camera_ = camera_;
        if (!player_of(marks_, player_x_, player_y_)) player_x_ = kMapX, player_y_ = kMapY;
    }
}

std::vector<MapQuad> OwnMap::now() const {
    std::vector<MapQuad> out = maps_;
    out.insert(out.end(), marks_.begin(), marks_.end());
    const float turn = follows_ && !live_ ? difference(camera_, taken_camera_) : 0;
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

}  // namespace nier::live
