#include "logo.h"

#include <algorithm>
#include <cmath>

namespace nier::live {

namespace {

constexpr float kSlack = 14;    // the picture is bent a little on its way to the screen that was measured
constexpr float kReach = 24;    // the tips of the emblem's blades are thin: how far from its ends there must be ink
constexpr float kMargin = 100;  // looked at around the logo: a piece with ink there is something else
constexpr int kInk = 64;

struct Canvas {
    float left, top, scale;  // texels per unit
    int width, height;
    std::vector<uint8_t> ink;

    Canvas(float l, float t, float r, float b, float s)
        : left(l), top(t), scale(s), width(int(std::lround((r - l) * s))), height(int(std::lround((b - t) * s))),
          ink(size_t(width) * height) {}
    float x(int k) const { return left + (float(k) + 0.5f) / scale; }
    float y(int k) const { return top + (float(k) + 0.5f) / scale; }
};

float ink_at(const LogoPicture& p, float x, float y) {
    x -= 0.5f, y -= 0.5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - float(x0), fy = y - float(y0);
    const auto at = [&](int i, int j) {
        return float(p.ink[size_t(std::clamp(j, 0, p.height - 1)) * p.width + std::clamp(i, 0, p.width - 1)]);
    };
    return (at(x0, y0) * (1 - fx) + at(x0 + 1, y0) * fx) * (1 - fy) + (at(x0, y0 + 1) * (1 - fx) + at(x0 + 1, y0 + 1) * fx) * fy;
}

void draw(Canvas& c, const LogoPiece& p) {
    const float det = p.m[0] * p.m[4] - p.m[1] * p.m[3];
    if (std::fabs(det) < 1e-9f || !p.picture || p.picture->ink.empty()) return;
    for (int j = 0; j < c.height; j++)
        for (int i = 0; i < c.width; i++) {
            const float x = c.x(i) - p.m[2], y = c.y(j) - p.m[5];
            const float u = (p.m[4] * x - p.m[1] * y) / det, v = (p.m[0] * y - p.m[3] * x) / det;
            if (u < p.left || u >= p.right || v < p.top || v >= p.bottom) continue;
            const float ink = ink_at(*p.picture, (u - p.left) / (p.right - p.left) * float(p.picture->width),
                                     (v - p.top) / (p.bottom - p.top) * float(p.picture->height));
            uint8_t& to = c.ink[size_t(j) * c.width + i];
            to = std::max(to, uint8_t(std::lround(ink)));
        }
}

// Where there is ink, in units; and how much of the logo's box is.
struct Ink {
    float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
    float cover = 0;
    float beside = 0;  // of the two strips right of the emblem, above and below the lettering, which are empty
};
Ink ink_of(const Canvas& c) {
    Ink r;
    int in = 0, inked = 0, strip = 0, strip_inked = 0;
    for (int j = 0; j < c.height; j++)
        for (int i = 0; i < c.width; i++) {
            const bool ink = c.ink[size_t(j) * c.width + i] >= kInk;
            const float x = c.x(i), y = c.y(j);
            if (ink) r.left = std::min(r.left, x), r.right = std::max(r.right, x), r.top = std::min(r.top, y), r.bottom = std::max(r.bottom, y);
            if (x > kLogoLeft && x < kLogoRight && y > kLogoTop && y < kLogoBottom) in++, inked += ink;
            if (x > 640 && x < kLogoRight && (y < 355 || y > 550)) strip++, strip_inked += ink;
        }
    r.cover = float(inked) / float(std::max(in, 1)), r.beside = float(strip_inked) / float(std::max(strip, 1));
    return r;
}

}  // namespace

bool logo_spot(const float b[4]) {
    const float x = (b[0] + b[2]) / 2, y = (b[1] + b[3]) / 2, w = b[2] - b[0], h = b[3] - b[1];
    return w >= 60 && h >= 20 && x > kLogoLeft && x < kLogoRight && y > kLogoTop && y < kLogoBottom;
}

LogoPicture logo_picture(const uint32_t* t, int width, int height) {
    LogoPicture p{width, height, std::vector<uint8_t>(size_t(width) * height)};
    const size_t n = p.ink.size();
    if (!n) return p;
    bool opaque = true;
    for (size_t k = 0; k < n && opaque; k++) opaque = t[k] >> 24 >= 250;
    const auto light = [&](size_t k) { return int((t[k] & 0xff) + (t[k] >> 8 & 0xff) + (t[k] >> 16 & 0xff)) / 3; };
    const int ground = light(0);
    int most = 0;
    for (size_t k = 0; k < n; k++) {
        const int v = opaque ? std::abs(light(k) - ground) : int(t[k] >> 24);
        p.ink[k] = uint8_t(v), most = std::max(most, v);
    }
    for (uint8_t& v : p.ink) v = most < 8 ? 0 : uint8_t(v * 255 / most);
    return p;
}

LogoPicture find_logo(const std::vector<LogoPiece>& pieces) {
    const auto outside = [](const Ink& i) {
        return i.left < kLogoLeft - kSlack || i.right > kLogoRight + kSlack || i.top < kLogoTop - kSlack || i.bottom > kLogoBottom + kSlack;
    };
    const auto rough = [] {
        return Canvas(kLogoLeft - kMargin, kLogoTop - kMargin, kLogoRight + kMargin, kLogoBottom + kMargin, 0.5f);
    };
    std::vector<const LogoPiece*> own;
    Canvas all = rough();
    for (const LogoPiece& p : pieces) {
        Canvas one = rough();
        draw(one, p);
        const Ink i = ink_of(one);
        if (i.right < i.left || outside(i)) continue;
        own.push_back(&p);
        for (size_t k = 0; k < all.ink.size(); k++) all.ink[k] = std::max(all.ink[k], one.ink[k]);
    }
    const Ink i = ink_of(all);
    if (own.empty() || i.left > kLogoLeft + kReach || i.right < kLogoRight - kReach || i.top > kLogoTop + kReach ||
        i.bottom < kLogoBottom - kReach || i.cover < 0.08f || i.cover > 0.6f || i.beside > 0.05f)
        return {};
    Canvas fine(i.left - 4, i.top - 4, i.right + 4, i.bottom + 4, 2);
    for (const LogoPiece* p : own) draw(fine, *p);
    return {fine.width, fine.height, std::move(fine.ink)};
}

}  // namespace nier::live
