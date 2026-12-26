#include "map_pieces.h"

#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace nier::live {

namespace {

constexpr int kVersion = 1;  // also of MapQuad::part (texture_key, nvn_ui_quads.cpp): another one when that changes
constexpr uint32_t kMagic = 0x3145504d;  // "MPE1"
constexpr int kMostSide = 1024;
constexpr size_t kMostPieces = 300, kMostMaps = 64;

uint64_t hash(uint64_t h, const void* data, size_t size) {
    for (size_t k = 0; k < size; k++) h = (h ^ static_cast<const uint8_t*>(data)[k]) * 0x100000001b3ull;
    return h;
}

// Whole or not at all, also when the game is closed meanwhile.
bool write_file(const std::string& path, const void* head, size_t head_size, const void* data, size_t size) {
    const std::string half = path + ".new";
    FILE* f = std::fopen(half.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(head, 1, head_size, f) == head_size && std::fwrite(data, 1, size, f) == size;
    if (std::fclose(f) != 0 || !ok || std::rename(half.c_str(), path.c_str()) != 0) return std::remove(half.c_str()), false;
    return true;
}

}  // namespace

PiecePicture half_picture(const uint32_t* texels, int width, int height) {
    PiecePicture out{width / 2, height / 2, {}};
    out.texels.reserve(size_t(out.width) * size_t(out.height));
    for (int y = 0; y < out.height; y++)
        for (int x = 0; x < out.width; x++) {
            const uint32_t* p = texels + size_t(2 * y) * size_t(width) + 2 * x;
            uint32_t mean = 0;
            for (int s = 0; s < 32; s += 8)
                mean |= (((p[0] >> s & 255) + (p[1] >> s & 255) + (p[width] >> s & 255) + (p[width + 1] >> s & 255) + 2) / 4) << s;
            out.texels.push_back(mean);
        }
    return out;
}

bool is_plain(const PiecePicture& p) {
    if (p.texels.empty()) return true;
    const uint32_t first = p.texels[p.texels.size() / 2];
    size_t others = 0;
    for (uint32_t t : p.texels)
        for (int s = 0; s < 32; s += 8)
            if (std::abs(int(t >> s & 255) - int(first >> s & 255)) > 12) {
                others++;
                break;
            }
    return others < p.texels.size() / 200;
}

std::string MapPieces::file(uint64_t name) const {
    char s[24];
    std::snprintf(s, sizeof s, "/%016llx", (unsigned long long)name);
    return folder_ + s;
}

uint64_t MapPieces::add(const PiecePicture& p) const {
    if (p.width < 1 || p.height < 1 || p.width > kMostSide || p.height > kMostSide || p.texels.size() != size_t(p.width) * size_t(p.height)) return 0;
    const uint32_t head[3] = {kMagic, uint32_t(p.width), uint32_t(p.height)};
    const uint64_t name = hash(hash(0xcbf29ce484222325ull, head, sizeof head), p.texels.data(), p.texels.size() * 4) | 1;
    mkdir(folder_.c_str(), 0700);
    return write_file(file(name), head, sizeof head, p.texels.data(), p.texels.size() * 4) ? name : 0;
}

bool MapPieces::read(uint64_t name, PiecePicture& out) const {
    FILE* f = std::fopen(file(name).c_str(), "rb");
    if (!f) return false;
    uint32_t head[3] = {};
    PiecePicture p;
    bool ok = std::fread(head, sizeof head, 1, f) == 1 && head[0] == kMagic && head[1] >= 1 && head[2] >= 1 && head[1] <= kMostSide && head[2] <= kMostSide;
    if (ok) {
        p.width = int(head[1]), p.height = int(head[2]);
        p.texels.resize(size_t(p.width) * size_t(p.height));
        ok = std::fread(p.texels.data(), 4, p.texels.size(), f) == p.texels.size();
    }
    std::fclose(f);
    if (!ok || (hash(hash(0xcbf29ce484222325ull, head, sizeof head), p.texels.data(), p.texels.size() * 4) | 1) != name) return false;
    out = std::move(p);
    return true;
}

bool MapPieces::save() const {
    std::string s;
    for (size_t k = 0; k < maps_.size(); k++)
        for (const MapPiece& p : maps_[k]) {
            char line[256];
            const MapQuad& q = p.look;
            std::snprintf(line, sizeof line, "%zu %llx %llx %d %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %d %d\n", k, (unsigned long long)p.part,
                          (unsigned long long)q.picture, int(p.plain), p.x, p.y, double(q.left), double(q.top), double(q.right), double(q.bottom),
                          double(q.alpha), double(q.fade), q.texture_width, q.texture_height);
            s += line;
        }
    char head[64];
    std::snprintf(head, sizeof head, "map pieces %d %zu %llx\n", kVersion, count(), (unsigned long long)hash(0xcbf29ce484222325ull, s.data(), s.size()));
    mkdir(folder_.c_str(), 0700);
    return write_file(folder_ + "/index", head, std::strlen(head), s.data(), s.size());
}

bool MapPieces::load() {
    maps_.clear();
    FILE* f = std::fopen((folder_ + "/index").c_str(), "rb");
    if (!f) return false;
    char line[256];
    int version = 0;
    size_t expected = 0;
    unsigned long long sum = 0;
    uint64_t have = 0xcbf29ce484222325ull;
    bool ok = std::fgets(line, sizeof line, f) && std::sscanf(line, "map pieces %d %zu %llx", &version, &expected, &sum) == 3 && version == kVersion &&
              expected <= kMostPieces;
    std::vector<std::vector<MapPiece>> maps;
    size_t n = 0;
    while (ok && std::fgets(line, sizeof line, f)) {
        have = hash(have, line, std::strlen(line));
        size_t map = 0;
        unsigned long long part = 0, picture = 0;
        int plain = 0;
        MapPiece p;
        MapQuad& q = p.look;
        ok = std::sscanf(line, "%zu %llx %llx %d %lf %lf %f %f %f %f %f %f %d %d", &map, &part, &picture, &plain, &p.x, &p.y, &q.left, &q.top, &q.right,
                         &q.bottom, &q.alpha, &q.fade, &q.texture_width, &q.texture_height) == 14 && map <= maps.size() && map < kMostMaps && part && picture;
        for (double v : {p.x, p.y, double(q.left), double(q.top), double(q.right), double(q.bottom), double(q.alpha), double(q.fade)})
            ok &= std::isfinite(v) && std::fabs(v) < 1e6;
        if (!ok) break;
        p.part = q.part = part, q.picture = picture, p.plain = plain != 0, q.m[0] = q.m[4] = 1;
        if (map == maps.size()) maps.emplace_back();
        maps[map].push_back(p), n++;
    }
    std::fclose(f);
    if (!ok || n != expected || have != sum) return false;
    maps_ = std::move(maps);
    return !maps_.empty();
}

const MapPiece* MapPieces::find(uint64_t part) const {
    for (const auto& map : maps_)
        for (const MapPiece& p : map)
            if (p.part == part) return &p;
    return nullptr;
}

size_t MapPieces::count() const {
    size_t n = 0;
    for (const auto& map : maps_) n += map.size();
    return n;
}

bool MapPieces::take(const std::vector<MapPiece>& pieces) {
    if (pieces.empty()) return false;
    std::vector<MapPiece> all = pieces;
    bool changed = false;
    // All that are kept of this map, by now perhaps as two, become one with it: on the plane of the first.
    size_t to = maps_.size();
    for (size_t k = 0; k < maps_.size();) {
        double dx = 0, dy = 0;
        if (!same_map(all, maps_[k], dx, dy)) {
            k++;
            continue;
        }
        std::vector<MapPiece> joined = maps_[k];
        for (MapPiece p : all) {
            p.x += dx, p.y += dy;
            const auto same = std::find_if(joined.begin(), joined.end(), [&](const MapPiece& o) { return o.part == p.part; });
            if (same != joined.end()) continue;
            changed = true;
            std::erase_if(joined, [&](const MapPiece& o) { return same_ground(o, p); });  // it has another picture now
            joined.push_back(p);
        }
        if (to < maps_.size()) {  // the second one
            maps_[to] = joined;
            maps_.erase(maps_.begin() + ptrdiff_t(k));
            changed = true;
        } else {
            maps_[to = k] = joined;
            k++;
        }
        all = std::move(joined);
    }
    if (to == maps_.size()) {
        // Known ones at other places than before: one of the two is wrong, so neither counts.
        if (std::any_of(all.begin(), all.end(), [&](const MapPiece& p) { return !p.plain && find(p.part); })) return false;
        if (maps_.size() >= kMostMaps || count() + all.size() > kMostPieces) return false;
        maps_.push_back(std::move(all)), changed = true;
    }
    return changed;
}

}  // namespace nier::live
