#include "map_looks.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>

namespace nier::live {

namespace {

static_assert(std::is_trivially_copyable_v<MapQuad>);
constexpr uint32_t kMagic = 0x314b4f4c, kVersion = 1;  // "LOK1"
constexpr uint32_t kMostKinds = 64, kMostQuads = 16, kMostPictures = 256, kMostSide = 1024;
constexpr size_t kMostBytes = 32u << 20;

uint64_t mix(uint64_t h, const void* data, size_t size) {
    for (size_t k = 0; k < size; k++) h = (h ^ static_cast<const uint8_t*>(data)[k]) * 0x100000001b3ull;
    return h;
}

struct Writer {
    std::vector<uint8_t> out;
    void bytes(const void* p, size_t n) { out.insert(out.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }
    template <class T> void put(const T& v) { bytes(&v, sizeof v); }
};
struct Reader {
    const std::vector<uint8_t>& in;
    size_t at = 0;
    bool bytes(void* p, size_t n) {
        if (n > in.size() - at) return false;
        std::memcpy(p, in.data() + at, n), at += n;
        return true;
    }
    template <class T> bool get(T& v) { return bytes(&v, sizeof v); }
};

bool sound(const MapQuad& q) {
    for (float v : {q.m[0], q.m[1], q.m[2], q.m[3], q.m[4], q.m[5], q.left, q.top, q.right, q.bottom, q.alpha, q.fade})
        if (!std::isfinite(v) || std::fabs(v) > 1e4f) return false;
    return true;
}

bool read(const std::vector<uint8_t>& data, MapLooks& out) {
    uint64_t sum = 0;
    if (data.size() < sizeof sum) return false;
    std::memcpy(&sum, data.data() + data.size() - sizeof sum, sizeof sum);
    if (sum != mix(0xcbf29ce484222325ull, data.data(), data.size() - sizeof sum)) return false;
    Reader r{data};
    uint32_t head[5];
    if (!r.get(head) || head[0] != kMagic || head[1] != kVersion || head[2] != sizeof(MapQuad) || head[3] > kMostKinds || head[4] > kMostPictures) return false;
    for (uint32_t k = 0; k < head[3]; k++) {
        uint32_t kind = 0, count = 0;
        if (!r.get(kind) || !r.get(count) || !count || count > kMostQuads) return false;
        auto& look = out.kinds[kind];
        for (uint32_t n = 0; n < count; n++) {
            MapQuad q;
            // Its numbers one by one: a flag that is neither 0 nor 1 must not become a bool.
            uint32_t icon = 0;
            if (!r.get(q.picture) || !r.get(q.part) || !r.get(q.m) || !r.get(q.left) || !r.get(q.top) || !r.get(q.right) || !r.get(q.bottom) ||
                !r.get(q.alpha) || !r.get(q.fade) || !r.get(q.texture_width) || !r.get(q.texture_height) || !r.get(icon) || !sound(q)) return false;
            q.icon = icon != 0;
            look.push_back(q);
        }
    }
    for (uint32_t k = 0; k < head[4]; k++) {
        uint64_t id = 0;
        uint32_t size[2];
        if (!r.get(id) || !r.get(size) || !size[0] || !size[1] || size[0] > kMostSide || size[1] > kMostSide) return false;
        LookPicture p{int(size[0]), int(size[1]), {}};
        if (size_t(size[0]) * size[1] * 4 > data.size() - r.at) return false;
        p.texels.resize(size_t(size[0]) * size[1]);
        if (!r.bytes(p.texels.data(), p.texels.size() * 4)) return false;
        out.pictures[id] = std::move(p);
    }
    for (const auto& [kind, look] : out.kinds)
        for (const MapQuad& q : look)
            if (!out.pictures.count(q.picture)) return false;
    return true;
}

}  // namespace

bool save_looks(const std::string& path, const MapLooks& looks) {
    std::map<uint64_t, uint64_t> names;
    std::map<uint64_t, const LookPicture*> pictures;
    if (looks.kinds.size() > kMostKinds) return false;
    for (const auto& [kind, look] : looks.kinds) {
        if (look.empty() || look.size() > kMostQuads) return false;
        for (const MapQuad& q : look) {
            const auto p = looks.pictures.find(q.picture);
            if (p == looks.pictures.end()) return false;
            const int size[2] = {p->second.width, p->second.height};
            if (size[0] < 1 || size[1] < 1 || size[0] > int(kMostSide) || size[1] > int(kMostSide) || p->second.texels.size() != size_t(size[0]) * size_t(size[1])) return false;
            if (names.count(q.picture)) continue;
            const uint64_t name = mix(mix(0x6c6f6f6b73ull, size, sizeof size), p->second.texels.data(), p->second.texels.size() * 4);
            names[q.picture] = name, pictures[name] = &p->second;
        }
    }
    if (pictures.size() > kMostPictures) return false;
    Writer w;
    const uint32_t head[5] = {kMagic, kVersion, uint32_t(sizeof(MapQuad)), uint32_t(looks.kinds.size()), uint32_t(pictures.size())};
    w.put(head);
    for (const auto& [kind, look] : looks.kinds) {
        w.put(kind), w.put(uint32_t(look.size()));
        for (const MapQuad& q : look) {
            w.put(names[q.picture]), w.put(q.part), w.put(q.m), w.put(q.left), w.put(q.top), w.put(q.right), w.put(q.bottom);
            w.put(q.alpha), w.put(q.fade), w.put(q.texture_width), w.put(q.texture_height), w.put(uint32_t(q.icon));
        }
    }
    for (const auto& [name, p] : pictures) {
        const uint32_t size[2] = {uint32_t(p->width), uint32_t(p->height)};
        w.put(name), w.put(size), w.bytes(p->texels.data(), p->texels.size() * 4);
    }
    w.put(mix(0xcbf29ce484222325ull, w.out.data(), w.out.size()));
    if (w.out.size() > kMostBytes) return false;
    // Whole or not at all, also when the game is closed meanwhile.
    const std::string half = path + ".new";
    FILE* f = std::fopen(half.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(w.out.data(), 1, w.out.size(), f) == w.out.size();
    if (std::fclose(f) != 0 || !ok || std::rename(half.c_str(), path.c_str()) != 0) return std::remove(half.c_str()), false;
    return true;
}

bool load_looks(const std::string& path, MapLooks& out) {
    out = {};
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::vector<uint8_t> data;
    uint8_t part[65536];
    for (size_t n; data.size() <= kMostBytes && (n = std::fread(part, 1, sizeof part, f)) > 0;) data.insert(data.end(), part, part + n);
    std::fclose(f);
    MapLooks found;
    if (data.size() > kMostBytes || !read(data, found)) return false;
    out = std::move(found);
    return true;
}

}  // namespace nier::live
