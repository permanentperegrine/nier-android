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

namespace {

struct Box {
    int left, top, right, bottom;  // the last two are outside
    int width() const { return right - left; }
    int height() const { return bottom - top; }
    bool operator==(const Box&) const = default;
};

// On the screen, as kLogoLeft and the others.
constexpr float kEmblem[4] = {kLogoLeft, kLogoTop, 614, kLogoBottom}, kLetters[4] = {615, 371, kLogoRight, 542};

bool like(const Box& b, const float to[4], float slack) {
    const float a = float(b.width()) / float(b.height()), want = (to[2] - to[0]) / (to[3] - to[1]);
    return a > want * (1 - slack) && a < want * (1 + slack);
}

// The boxes of what belongs together, when ink up to `gap` cells apart does; in texels, exactly around the ink.
std::vector<Box> groups(const LogoPicture& p, const std::vector<uint8_t>& cells, int cell, int w, int h, int gap) {
    std::vector<uint8_t> wide(cells.size()), near(cells.size());  // spread by half the gap each way
    const int r = (gap + 1) / 2;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            if (cells[size_t(y) * w + x])
                for (int k = std::max(0, x - r); k <= std::min(w - 1, x + r); k++) wide[size_t(y) * w + k] = 1;
    for (int y = 0; y < h; y++)
        for (int k = std::max(0, y - r); k <= std::min(h - 1, y + r); k++)
            for (int x = 0; x < w; x++) near[size_t(k) * w + x] |= wide[size_t(y) * w + x];
    std::vector<Box> out;
    std::vector<int> stack;
    for (int start = 0; start < w * h; start++) {
        if (near[start] != 1) continue;
        Box b{w, h, 0, 0};
        near[start] = 2, stack.push_back(start);
        while (!stack.empty()) {
            const int at = stack.back(), x = at % w, y = at / w;
            stack.pop_back();
            if (cells[at]) b = {std::min(b.left, x), std::min(b.top, y), std::max(b.right, x + 1), std::max(b.bottom, y + 1)};
            const auto go = [&](int to, bool in) {
                if (in && near[to] == 1) near[to] = 2, stack.push_back(to);
            };
            go(at - 1, x > 0), go(at + 1, x + 1 < w), go(at - w, y > 0), go(at + w, y + 1 < h);
        }
        if (b.width() * cell < 60 || b.height() * cell < 40) continue;
        Box t{p.width, p.height, 0, 0};
        for (int y = b.top * cell; y < std::min(p.height, b.bottom * cell); y++)
            for (int x = b.left * cell; x < std::min(p.width, b.right * cell); x++)
                if (p.ink[size_t(y) * p.width + x] >= kInk)
                    t = {std::min(t.left, x), std::min(t.top, y), std::max(t.right, x + 1), std::max(t.bottom, y + 1)};
        out.push_back(t);
    }
    return out;
}

LogoPiece place(const LogoPicture& p, const Box& b, const float to[4]) {
    auto cut = std::make_shared<LogoPicture>(LogoPicture{b.width(), b.height(), {}});
    for (int y = b.top; y < b.bottom; y++)
        cut->ink.insert(cut->ink.end(), p.ink.begin() + ptrdiff_t(y) * p.width + b.left, p.ink.begin() + ptrdiff_t(y) * p.width + b.right);
    LogoPiece out;
    out.picture = std::move(cut);
    out.m[0] = out.m[4] = 1;
    out.left = to[0], out.top = to[1], out.right = to[2], out.bottom = to[3];
    return out;
}

// The two halves of the emblem mirror each other.
bool mirrored(const LogoPicture& p, const Box& b) {
    int both = 0, any = 0;
    const int step = std::max(1, b.height() / 100), reach = std::max(1, b.width() / 100);
    const auto ink = [&](int x, int y, int r) {
        for (int k = std::max(b.left, x - r); k <= std::min(b.right - 1, x + r); k++)
            if (p.ink[size_t(y) * p.width + k] >= kInk) return true;
        return false;
    };
    for (int y = b.top; y < b.bottom; y += step)
        for (int x = b.left; x < b.right; x += step)
            if (ink(x, y, 0)) any++, both += ink(b.left + b.right - 1 - x, y, reach);
    return any && both * 10 >= any * 7;
}

// Two lines of text: nothing between them, over the whole width.
bool two_lines(const LogoPicture& p, const Box& b) {
    const auto inked = [&](float from, float to) {
        const auto row = [&](float y) { return b.top + int((y - kLetters[1]) / (kLetters[3] - kLetters[1]) * float(b.height())); };
        int n = 0;
        for (int y = row(from); y < row(to); y++)
            for (int x = b.left; x < b.right; x++) n += p.ink[size_t(y) * p.width + x] >= kInk;
        return n;
    };
    return !inked(494, 502) && inked(380, 480) && inked(510, 535);
}

}  // namespace

LogoPicture logo_in_texture(const LogoPicture& p) {
    if (p.width < 200 || p.height < 60) return {};
    const int cell = std::max(1, std::max(p.width, p.height) / 512), w = (p.width + cell - 1) / cell, h = (p.height + cell - 1) / cell;
    std::vector<uint8_t> cells(size_t(w) * h);
    size_t ink = 0;
    for (int y = 0; y < p.height; y++)
        for (int x = 0; x < p.width; x++)
            if (p.ink[size_t(y) * p.width + x] >= kInk) cells[size_t(y / cell) * w + x / cell] = 1, ink++;
    if (!ink || ink > p.ink.size() * 7 / 10) return {};
    std::vector<Box> emblems, letters;
    const auto add = [](std::vector<Box>& to, const Box& b) {
        if (std::find(to.begin(), to.end(), b) == to.end()) to.push_back(b);
    };
    const float all[4] = {kLogoLeft, kLogoTop, kLogoRight, kLogoBottom};
    for (int gap : {0, 1, 2, 3, 4, 6, 8, 11, 15, 20, 27})
        for (const Box& b : groups(p, cells, cell, w, h, gap)) {
            if (like(b, all, 0.06f) && b.width() > 200)
                if (LogoPicture logo = find_logo({place(p, b, all)}); !logo.ink.empty()) return logo;
            if (like(b, kEmblem, 0.08f) && mirrored(p, b)) add(emblems, b);
            if (like(b, kLetters, 0.08f) && two_lines(p, b)) add(letters, b);
        }
    for (const Box& e : emblems)
        for (const Box& l : letters) {
            const float by = float(e.height()) / (kEmblem[3] - kEmblem[1]) / (float(l.width()) / (kLetters[2] - kLetters[0]));
            if (by < 0.88f || by > 1.12f) continue;
            if (LogoPicture logo = find_logo({place(p, e, kEmblem), place(p, l, kLetters)}); !logo.ink.empty()) return logo;
        }
    return {};
}

}  // namespace nier::live
