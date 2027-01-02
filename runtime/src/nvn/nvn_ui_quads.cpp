// nvn_ui_quads.h: the watched draws, and their pictures. A picture is made by the draw itself, recorded a second time
// into an image of ours: the same pipeline without blending, the matrix changed so that the quad fills the image, and
// white in place of the rendered mask that clips the element on the screen.
#include "nvn_ui_quads.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <utility>

#include "nvn_draw_state.h"
#include "nvn_readback.h"

namespace nx::nvn {

using namespace nx::vk;
using namespace replay;

namespace {

constexpr uint32_t kSide = 1024;    // of the image the pictures are drawn into, and so the largest picture
constexpr float kWide = 1600, kHigh = 900;  // the 2D layer's units
constexpr size_t kLooks = 6;        // pictures of one part of a texture in different colours; more: the last one again
constexpr size_t kMostPictures = 400;
constexpr uint32_t kMaskEvery = 20;  // a mask's picture is made again after so many of its draws
constexpr size_t kMostSpots = 300;  // pictures made for UiQuadWatch::spot in all
constexpr uint32_t kSheetEvery = 600;  // a texture is handed to UiQuadWatch::sheet again after so many of its draws
constexpr int kMostSheets = 20;     // in all

std::mutex g_lock;  // g_forget
std::vector<uint64_t> g_forget;
UiQuadWatch g_watch;
std::atomic<bool> g_watched{false};

// The rest belongs to the replay (under the GPU lock).
struct Part {
    std::vector<uint64_t> looks;  // ids whose pictures are made or on their way
};
struct Pending {
    Readback copy;
    uint64_t id = 0;
    bool spot = false;
};
UiFrame g_quads;
std::set<uint64_t> g_spots;  // the pictures made for UiQuadWatch::spot
struct Mask {
    uint64_t picture = 0;  // the last one made
    uint32_t draws = 0, made = 0;
};
std::map<uint64_t, Mask> g_masks;  // those of its masks, by the quad's place
float g_element_fade = -1;  // of the frame's first quad: that of the whole element
std::map<uint64_t, Part> g_parts;  // by texture contents and place in it
size_t g_pictures = 0;
Pending g_pending[4];
UiQuadCounts g_counts;
GpuImage g_canvas, g_white;
VkImageView g_canvas_view = VK_NULL_HANDLE;
bool g_failed = false;

bool make_image(GpuImage& img, VkImageView& view, uint32_t side, VkImageUsageFlags usage) {
    VkDevice d = vk_device();
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = VK_FORMAT_R8G8B8A8_UNORM;
    ci.extent = {side, side, 1};
    ci.mipLevels = ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.usage = usage;
    if (p_vkCreateImage(d, &ci, nullptr, &img.image) != VK_SUCCESS) return false;
    VkMemoryRequirements req{};
    p_vkGetImageMemoryRequirements(d, img.image, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (p_vkAllocateMemory(d, &ai, nullptr, &img.memory) != VK_SUCCESS ||
        p_vkBindImageMemory(d, img.image, img.memory, 0) != VK_SUCCESS)
        return false;
    img.format = ci.format, img.width = img.height = side;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = img.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = ci.format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    return p_vkCreateImageView(d, &vi, nullptr, &view) == VK_SUCCESS;
}

bool make_images(VkCommandBuffer cb) {
    if (g_white.view) return true;
    if (!make_image(g_canvas, g_canvas_view, kSide, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT) ||
        !make_image(g_white, g_white.view, 1, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT))
        return false;
    transition(cb, g_white, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkClearColorValue white{{1, 1, 1, 1}};
    VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    p_vkCmdClearColorImage(cb, g_white.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &white, 1, &r);
    transition(cb, g_white, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return true;
}

// A uniform block's first floats; false when it is shorter.
bool block_floats(int index, float* out, size_t count) {
    const Range& r = g_state.uniforms[0][index];
    const uint8_t* p = r.address && r.size >= count * 4 ? guest_bytes(r.address) : nullptr;
    if (p) std::memcpy(out, p, count * 4);
    return p != nullptr;
}

// The range of attribute `location` (`count` floats) over the draw's quad number `quad`.
bool corners(uint32_t location, int count, bool indexed, const Cmd& c, int quad, float* lo, float* hi) {
    if (location >= g_state.attribs.size()) return false;
    const VertexAttrib& va = g_state.attribs[location];
    if (va.stream >= g_state.streams.size() || va.stream >= 16) return false;
    const Range& vb = g_state.vertex_buffers[va.stream];
    const uint8_t* base = vb.address ? guest_bytes(vb.address) : nullptr;
    const uint8_t* ib = indexed ? guest_bytes(c.a[0]) : nullptr;
    if (!base || (indexed && !ib)) return false;
    const uint32_t stride = g_state.streams[va.stream].stride, wide = c.mask == 0 ? 1 : c.mask == 1 ? 2 : 4;
    std::fill_n(lo, count, 1e9f), std::fill_n(hi, count, -1e9f);
    for (int k = quad * 6; k < quad * 6 + 6; k++) {
        uint32_t v = 0;
        if (indexed) std::memcpy(&v, ib + uint32_t(k) * wide, wide), v += uint32_t(c.i[1]);
        else v = uint32_t(c.i[0] + k);
        const uint64_t at = uint64_t(v) * stride + va.offset;
        if (at + uint64_t(count) * 4 > vb.size) return false;
        float p[4];
        std::memcpy(p, base + at, size_t(count) * 4);
        for (int j = 0; j < count; j++) lo[j] = std::min(lo[j], p[j]), hi[j] = std::max(hi[j], p[j]);
    }
    return true;
}

uint64_t mix(uint64_t h, uint64_t v) {
    h = (h ^ v) * 0x9E3779B97F4A7C15ull;
    return h ^ h >> 29;
}
uint64_t mix(uint64_t h, float v, float steps) { return mix(h, uint64_t(int64_t(std::lround(v * steps)))); }

// The texture's name and a sample of its contents: another area's map takes the memory of the last one's.
uint64_t texture_key(uint64_t texture, const Texture& t, uint64_t* sample = nullptr) {
    const uint64_t h = mix(1, uint64_t(t.width) << 32 | t.height);
    if (!t.memory || !t.storage_size) return mix(h, texture);
    const uint64_t s = sample_memory(reinterpret_cast<const uint8_t*>(t.memory), t.storage_size);
    if (sample) *sample = s;
    return mix(h, s);
}

// The draw again, filling width x height of our image, copied into `out`. False: nothing recorded, try another time.
bool draw_picture(VkCommandBuffer cb, uint32_t mode, bool indexed, const Cmd& c,
                  const std::vector<const ShaderInfo*>& shaders, const ShaderInfo* vs, const ShaderInfo* fs,
                  const ProgramLayout& layout, const UiQuad& q, int quad, float gain, uint64_t mask, int width, int height, Readback& out) {
    PipelineKey key;
    std::memset(&key, 0, sizeof key);
    key.vs = vs, key.fs = fs;
    key.topology = mode;
    key.attrib_count = uint32_t(std::min<size_t>(g_state.attribs.size(), 16));
    std::copy_n(g_state.attribs.begin(), key.attrib_count, key.attribs);
    key.stream_count = uint32_t(std::min<size_t>(g_state.streams.size(), 16));
    std::copy_n(g_state.streams.begin(), key.stream_count, key.streams);
    std::copy_n(g_state.blend, 8, key.blend);
    key.color = g_state.color, key.mask = g_state.mask, key.depth = g_state.depth, key.polygon = g_state.polygon;
    key.color.blend_enable[0] = 0, key.mask.mask[0] = 0xf;
    key.color_count = 1, key.color_formats[0] = VK_FORMAT_R8G8B8A8_UNORM;
    VkPipeline pipeline = graphics_pipeline(key, layout);
    if (!pipeline) return false;  // still compiling
    if (out.size < uint64_t(width) * height * 4 && !readback_make(out, uint64_t(width) * height * 4)) {
        g_failed = true;
        return false;
    }

    std::vector<uint8_t> block(g_state.uniforms[0][1].size);
    std::memcpy(block.data(), guest_bytes(g_state.uniforms[0][1].address), block.size());
    float row[8] = {kWide / (q.right - q.left), 0, 0, -q.left * kWide / (q.right - q.left),
                    0, kHigh / (q.bottom - q.top), 0, -q.top * kHigh / (q.bottom - q.top)};
    std::memcpy(block.data(), row, sizeof row);
    const float opaque = 1;  // UiQuad::alpha and fade have what it is drawn with
    const float alpha = gain;
    std::memcpy(block.data() + 19 * 4, &alpha, 4), std::memcpy(block.data() + 23 * 4, &opaque, 4);

    pass_end_only(cb, 6);
    if (!make_images(cb)) {
        g_failed = true;
        log("nvn: ui quads: no memory for their pictures");
        return false;
    }
    SetOverride other;
    other.uniform = 1, other.bytes = block.data(), other.size = block.size();
    other.texture = mask, other.view = mask ? g_white.view : VK_NULL_HANDLE;
    g_set_override = &other;
    build_sets(cb, shaders, layout);
    g_set_override = nullptr;
    DrawInputs in;
    if (!draw_inputs_shared(cb, vs, indexed, c, in)) return false;

    transition(cb, g_canvas, VK_IMAGE_LAYOUT_GENERAL);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = g_canvas_view, color.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo none{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    const VkExtent2D extent{kSide, kSide};
    const bool objects = render_pass_objects();
    if (objects) {
        begin_render_pass(cb, 1, key.color_formats, &color, VK_FORMAT_UNDEFINED, none, none, extent);
    } else {
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, extent};
        ri.layerCount = ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &color;
        p_vkCmdBeginRendering(cb, &ri);
    }
    p_vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    bind_sets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, layout);
    for (uint32_t s = 0; s < 15; s++)
        if (in.used >> s & 1) {
            VkDeviceSize off = in.vertex[s].offset;
            p_vkCmdBindVertexBuffers(cb, s, 1, &in.vertex[s].buffer, &off);
        }
    const Upload zero = zero_stream();
    VkDeviceSize zero_off = zero.offset;
    p_vkCmdBindVertexBuffers(cb, 15, 1, &zero.buffer, &zero_off);
    const VkViewport vp{0, float(height), float(width), -float(height), 0, 1};  // as draw() turns NVN's (nvn_draw.cpp)
    const VkRect2D sc{{0, 0}, {uint32_t(width), uint32_t(height)}};
    p_vkCmdSetViewport(cb, 0, 1, &vp);
    p_vkCmdSetScissor(cb, 0, 1, &sc);
    p_vkCmdSetBlendConstants(cb, g_state.blend_color);
    raster_dynamic(cb, false);
    if (indexed) {
        p_vkCmdBindIndexBuffer(cb, in.index.buffer, in.index.offset, in.index_type);
        p_vkCmdDrawIndexed(cb, 6, 1, uint32_t(quad * 6), c.i[1], uint32_t(c.i[2]));
    } else {
        p_vkCmdDraw(cb, 6, 1, uint32_t(c.i[0] + quad * 6), uint32_t(c.i[2]));
    }
    if (objects) p_vkCmdEndRenderPass(cb);
    else p_vkCmdEndRendering(cb);
    pass_mark_written(0);  // the next draw binds and sets everything again
    transition(cb, g_canvas, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    readback_copy(cb, g_canvas, 0, 0, width, height, out);
    return true;
}

// The picture and the mask of the draw, which the GPU draws. Where nothing cuts the quad out, a small white texture is in
// the mask's place, after the picture.
void textures_of(uint64_t& texture, uint64_t& mask) {
    for (const ResolvedTexture& r : g_textures.resolved) {
        const Texture* x = r.texture ? get<Texture>(r.texture) : nullptr;
        if (!x || !x->image) continue;
        uint64_t& to = x->image->rendered ? mask : texture;
        if (!to || x->image->rendered) to = r.texture;
    }
}

Pending* free_pending() {
    for (Pending& p : g_pending)
        if (!p.copy.busy) return &p;
    return nullptr;
}

// The mask's texels under a box on the screen, all of those it touches. False: nothing recorded.
bool copy_mask(VkCommandBuffer cb, GpuImage& img, const float box[4], Readback& out) {
    if (img.format != VK_FORMAT_R8G8B8A8_UNORM && img.format != VK_FORMAT_R8G8B8A8_SRGB) return false;
    const float sx = float(img.width) / kWide, sy = float(img.height) / kHigh;
    const int x0 = std::clamp(int(std::floor(box[0] * sx)), 0, int(img.width)), x1 = std::clamp(int(std::ceil(box[2] * sx)), 0, int(img.width));
    const int y0 = std::clamp(int(std::floor(box[1] * sy)), 0, int(img.height)), y1 = std::clamp(int(std::ceil(box[3] * sy)), 0, int(img.height));
    if (x1 <= x0 || y1 <= y0) return false;
    const uint64_t size = uint64_t(x1 - x0) * uint64_t(y1 - y0) * 4;
    if (out.size < size && !readback_make(out, size)) return false;
    pass_end_only(cb, 6);
    transition(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    readback_copy(cb, img, x0, y0, x1 - x0, y1 - y0, out);
    pass_mark_written(0);  // the next draw binds and sets everything again
    return true;
}

// UiQuadWatch::spot.
void spot_drawn(VkCommandBuffer cb, uint32_t mode, bool indexed, const Cmd& c, const std::vector<const ShaderInfo*>& shaders,
                const ShaderInfo* vs, const ShaderInfo* fs, const ProgramLayout& layout) {
    const int count = indexed ? c.i[0] : c.i[1];
    float space[40], block[24];
    if (count < 6 || count % 6 != 0 || g_failed || !block_floats(0, space, 40) || !block_floats(1, block, 24)) return;
    // The flat space of 1600x900 units, or the one with a camera 1000 in front of the same plane, which at depth 0 puts
    // everything in the same place (to 0.2%).
    const bool flat = std::fabs(space[32] * kWide - 2) < 0.01f;
    const bool deep = space[0] == 1 && space[3] == -kWide / 2 && std::fabs(space[32] * 0.8f - 1) < 0.01f;
    if (!flat && !deep) return;
    uint64_t texture = 0, mask = 0;
    textures_of(texture, mask);
    if (!texture) return;
    const Texture& x = *get<Texture>(texture);
    uint64_t key = 0;
    for (int quad = 0; quad * 6 < count && g_quads.spot.size() < 64; quad++) {
        float uv0[2], uv1[2], lo[2], hi[2];
        if (!corners(0, 2, indexed, c, quad, lo, hi) || hi[0] - lo[0] < 0.01f || hi[1] - lo[1] < 0.01f) continue;
        float box[4] = {1e9f, 1e9f, -1e9f, -1e9f};
        for (int k = 0; k < 4; k++) {
            const float u = k & 1 ? hi[0] : lo[0], v = k & 2 ? hi[1] : lo[1];
            const float px = block[0] * u + block[1] * v + block[3], py = block[4] * u + block[5] * v + block[7];
            box[0] = std::min(box[0], px), box[1] = std::min(box[1], py), box[2] = std::max(box[2], px), box[3] = std::max(box[3], py);
        }
        if (!g_watch.spot(box) || !corners(1, 2, indexed, c, quad, uv0, uv1)) continue;
        UiQuad q;
        q.m[0] = block[0], q.m[1] = block[1], q.m[2] = block[3], q.m[3] = block[4], q.m[4] = block[5], q.m[5] = block[7];
        q.left = lo[0], q.top = lo[1], q.right = hi[0], q.bottom = hi[1];
        q.texture_width = int(x.width), q.texture_height = int(x.height);
        float colour[4], most[4];
        if (!corners(3, 4, indexed, c, quad, colour, most) || most[3] < 0.02f) continue;
        const float gain = 1 / std::min(1.0f, most[3]);  // made as if the vertices were not faint
        GpuImage* cut = mask ? get<Texture>(mask)->image.get() : nullptr;
        if (cut) {
            uint64_t place = 78;
            for (float v : box) place = mix(place, v, 1);
            if (g_masks.size() >= kMostSpots && !g_masks.count(place)) continue;
            Mask& m = g_masks[place];
            q.masked = true;
            if (m.draws++ % kMaskEvery == 0)
                if (Pending* free = free_pending(); free && copy_mask(cb, *cut, box, free->copy)) {
                    m.picture = mix(place, uint64_t(m.draws));
                    free->id = m.picture, free->spot = true;
                    if (m.made++ == 0)
                        log("nvn: ui quads: spot at %.0f %.0f %.0f %.0f is cut out by a %ux%u mask, texture %ux%u, fs %s, alpha %.2f %.2f%s",
                            double(box[0]), double(box[1]), double(box[2]), double(box[3]), cut->width, cut->height, x.width,
                            x.height, fs->hash.c_str(), double(block[19]), double(most[3]), flat ? "" : ", deep");
                }
            if (!m.picture) continue;
            q.picture = m.picture;
            // The place of what copy_mask copied.
            const float same[6] = {1, 0, 0, 0, 1, 0}, sx = float(cut->width) / kWide, sy = float(cut->height) / kHigh;
            std::copy(same, same + 6, q.m);
            q.left = std::max(0.0f, std::floor(box[0] * sx)) / sx, q.right = std::min(float(cut->width), std::ceil(box[2] * sx)) / sx;
            q.top = std::max(0.0f, std::floor(box[1] * sy)) / sy, q.bottom = std::min(float(cut->height), std::ceil(box[3] * sy)) / sy;
            g_quads.spot.push_back(q);
            continue;
        }
        if (!key) key = mix(texture_key(texture, x), 77);
        q.part = key;
        for (float v : {uv0[0], uv0[1], uv1[0], uv1[1]}) q.part = mix(q.part, v, 8192);
        q.picture = q.part;
        if (!g_spots.count(q.picture)) {
            Pending* free = free_pending();
            if (!free || g_spots.size() >= kMostSpots) continue;
            const float wide = std::fabs(uv1[0] - uv0[0]) * float(x.width), high = std::fabs(uv1[1] - uv0[1]) * float(x.height);
            const int width = std::clamp(int(std::lround(wide)), 1, int(kSide)), height = std::clamp(int(std::lround(high)), 1, int(kSide));
            if (!draw_picture(cb, mode, indexed, c, shaders, vs, fs, layout, q, quad, gain, mask, width, height, free->copy)) continue;
            free->id = q.picture, free->spot = true;
            g_spots.insert(q.picture);
            log("nvn: ui quads: spot %zu at %.0f %.0f %.0f %.0f, %dx%d of texture %llx (%ux%u f%x), fs %s, alpha %.2f %.2f%s",
                g_spots.size(), double(box[0]), double(box[1]), double(box[2]), double(box[3]), width, height,
                (unsigned long long)texture, x.width, x.height, x.format, fs->hash.c_str(), double(block[19]), double(most[3]),
                flat ? "" : ", deep");
        }
        g_quads.spot.push_back(q);
    }
}

// UiQuadWatch::sheet.
void sheet_drawn() {
    static std::map<uint64_t, uint32_t> draws;  // by texture
    static int given = 0;
    if (given >= kMostSheets) return;
    uint64_t texture = 0, mask = 0;
    textures_of(texture, mask);
    if (!texture) return;
    const Texture& x = *get<Texture>(texture);
    if (x.width != g_watch.sheet_side || x.height != g_watch.sheet_side || x.format != g_watch.sheet_format || !x.memory || !x.storage_size) return;
    if (draws[texture]++ % kSheetEvery != 0) return;
    given++;
    g_watch.sheet(reinterpret_cast<const uint8_t*>(x.memory), x.storage_size, x.block_height_gobs);
}

// UiQuadWatch::own_icons for a draw, `block` being the first two rows of its uniform block 1.
bool own_icons(bool indexed, const Cmd& c, const float* block) {
    if (!g_watch.own_icons) return false;
    const int count = indexed ? c.i[0] : c.i[1];
    std::vector<std::array<float, 2>> middles;
    for (int quad = 0; quad * 6 < count; quad++) {
        float lo[2], hi[2];
        if (!corners(0, 2, indexed, c, quad, lo, hi)) return false;
        const float u = (lo[0] + hi[0]) / 2, v = (lo[1] + hi[1]) / 2;
        middles.push_back({block[0] * u + block[1] * v + block[3], block[4] * u + block[5] * v + block[7]});
    }
    return g_watch.own_icons(middles);
}

}  // namespace

void set_ui_quad_watch(UiQuadWatch watch) {
    g_watch = std::move(watch);
    g_watched = true;  // from here on the replay reads g_watch
}

UiQuadCounts take_ui_quad_counts() {
    UiQuadCounts c = std::exchange(g_counts, {});
    c.pictures = g_pictures, c.failed = g_failed;
    return c;
}

void forget_ui_picture(uint64_t id) {
    std::lock_guard lk(g_lock);
    g_forget.push_back(id);
}

bool replay::ui_quad_hidden(uint32_t mode, bool indexed, const Cmd& c, const ShaderInfo* vs, const ShaderInfo* fs) {
    if (!g_watched || !fs || mode != 4) return false;
    const UiQuadWatch& w = g_watch;
    if (vs->hash != w.vs || !w.wanted()) return false;
    const bool border = fs->hash == w.border_fs[0] || fs->hash == w.border_fs[1], icons = fs->hash == w.icons_fs;
    if (!border && !icons && fs->hash != w.fs) return false;
    const bool hide = w.hidden && w.hidden();
    if (!hide && (!border || g_quads.has_border)) return false;  // nothing to find out
    if (!border && !icons) return g_quads.has_border;
    const int count = indexed ? c.i[0] : c.i[1];
    float block[8];
    if (count < 6 || count % 6 != 0 || (border && count != 6 && count != 54) || !block_floats(1, block, 8)) return false;
    float box[4] = {1e9f, 1e9f, -1e9f, -1e9f};
    for (int quad = 0; quad * 6 < count; quad++) {
        float lo[2], hi[2];
        if (!corners(0, 2, indexed, c, quad, lo, hi)) return false;
        for (int k = 0; k < 4; k++) {
            const float u = k & 1 ? hi[0] : lo[0], v = k & 2 ? hi[1] : lo[1];
            const float x = block[0] * u + block[1] * v + block[3], y = block[4] * u + block[5] * v + block[7];
            box[0] = std::min(box[0], x), box[1] = std::min(box[1], y), box[2] = std::max(box[2], x), box[3] = std::max(box[3], y);
        }
    }
    const float x = (box[0] + box[2]) / 2, y = (box[1] + box[3]) / 2;
    if (icons)
        return g_quads.has_border && ((x >= w.icons_area[0] && y >= w.icons_area[1] && x <= w.icons_area[2] && y <= w.icons_area[3]) ||
                                      own_icons(indexed, c, block));
    if (count == 54) {
        bool same = true;
        for (int k = 0; k < 4; k++) same &= std::fabs(box[k] - w.border[k]) < 4;
        g_quads.has_border |= same;
        return hide && same;
    }
    // A mark at a corner: 20 wide, its middle 6 inside.
    const auto near = [](float a, float from, float to) { return std::fabs(a - from - 6) < 3 || std::fabs(a - to + 6) < 3; };
    return hide && g_quads.has_border && box[2] - box[0] < 24 && box[3] - box[1] < 24 && near(x, w.border[0], w.border[2]) &&
           near(y, w.border[1], w.border[3]);
}

float replay::ui_quad_moved(uint32_t mode, const ShaderInfo* vs) {
    if (!g_watched || mode != 4 || g_state.depth.depth_test) return 0;
    const UiQuadWatch& w = g_watch;
    if (w.move.down == 0 || (vs->hash != w.move.vs[0] && vs->hash != w.move.vs[1]) || !w.hidden || !w.hidden()) return 0;
    float matrix[12];
    return block_floats(1, matrix, 12) ? w.move.by(matrix) / kHigh : 0;
}

void replay::ui_quad_drawn(VkCommandBuffer cb, const Targets& t, uint32_t mode, bool indexed, const Cmd& c,
                           const std::vector<const ShaderInfo*>& shaders, const ShaderInfo* vs, const ShaderInfo* fs,
                           const ProgramLayout& layout) {
    if (!g_watched || !fs || t.color_count == 0) return;
    const UiQuadWatch& w = g_watch;
    if (!g_quads.has_view && fs->hash == w.view_fs && vs->hash == w.view_vs) {
        float v[16];
        if (!block_floats(0, v, 16) || v[12] != 0 || v[13] != 0 || v[14] != 0 || v[15] != 1) return;
        std::memcpy(g_quads.view, v, sizeof g_quads.view), g_quads.has_view = true;
        return;
    }
    if (vs->hash == w.vs && mode == 4 && w.spot_wanted && w.spot_wanted()) spot_drawn(cb, mode, indexed, c, shaders, vs, fs, layout);
    if (vs->hash == w.vs && mode == 4 && w.sheet_wanted && w.sheet_wanted()) sheet_drawn();
    const bool icons = fs->hash == w.icons_fs;
    if ((!icons && fs->hash != w.fs) || vs->hash != w.vs || mode != 4 || !w.wanted()) return;
    const int count = indexed ? c.i[0] : c.i[1];
    g_counts.draws++;
    struct Clock {
        uint64_t from = plat::monotonic_ns();
        ~Clock() { g_counts.spent_ns += plat::monotonic_ns() - from; }
    } clock;
    if (count < 6 || count % 6 != 0 || (!icons && count != 6)) return void(g_counts.other_shape++);
    float space[40], block[28];
    if (!block_floats(0, space, 40) || !block_floats(1, block, 28)) return;
    // Block 0: two matrices (none here), then 1600x900 units to the screen.
    if (space[0] != 1 || space[3] != 0 || space[5] != 1 || space[7] != 0 || std::fabs(space[32] * kWide - 2) > 0.01f) {
        g_counts.other_space++;
        static bool said = false;
        if (!said) said = true, log("nvn: ui quads: another space than expected, left out");
        return;
    }
    // Without a picture it is no part of the element: the pause menu has the game's last frame behind it with the same
    // shader.
    uint64_t texture = 0, mask = 0;
    textures_of(texture, mask);
    if (!texture) return void(g_counts.no_texture++);
    Texture& x = *get<Texture>(texture);

    uint64_t sample = 0;
    const uint64_t key = texture_key(texture, x, &sample);
    // The image still has what was in the memory before: another piece of the map. Pictures are made once, so this one
    // would stay under the new piece's name. Uploaded again with the next draw, and the picture is made then.
    const bool stale = sample && x.image && image_stale(x, *x.image, sample);
    if (stale) {
        x.mark_dirty(0, UINT64_MAX);
        static uint64_t n = 0;
        if (++n <= 40 || n % 100 == 0)
            log("nvn: ui quads: texture %llx (%ux%u L%u at %llx) has older contents on the GPU, uploaded again (%llu "
                "times in all)", (unsigned long long)texture, x.width, x.height, x.levels, (unsigned long long)x.memory,
                (unsigned long long)n);
    }
    const bool own = icons && own_icons(indexed, c, block);
    for (int quad = 0; quad * 6 < count; quad++) {
        if (g_quads.quads.size() >= 256) {
            g_counts.full++;
            break;
        }
        float uv0[2], uv1[2], lo[2], hi[2], colour[4], most[4];
        if (!corners(0, 2, indexed, c, quad, lo, hi) || !corners(1, 2, indexed, c, quad, uv0, uv1) ||
            !corners(3, 4, indexed, c, quad, colour, most) || hi[0] - lo[0] < 0.01f || hi[1] - lo[1] < 0.01f)
            continue;
        UiQuad q;
        q.m[0] = block[0], q.m[1] = block[1], q.m[2] = block[3], q.m[3] = block[4], q.m[4] = block[5], q.m[5] = block[7];
        q.icon = icons, q.own = own;
        if (icons && !own) {  // the shader draws other things than the map's as well
            const float u = (lo[0] + hi[0]) / 2, v = (lo[1] + hi[1]) / 2;
            const float px = q.m[0] * u + q.m[1] * v + q.m[2], py = q.m[3] * u + q.m[4] * v + q.m[5];
            if (!(px >= w.icons_area[0] && py >= w.icons_area[1] && px <= w.icons_area[2] && py <= w.icons_area[3])) continue;
        }
        q.left = lo[0], q.top = lo[1], q.right = hi[0], q.bottom = hi[1];
        q.texture_width = int(x.width), q.texture_height = int(x.height);
        q.fade = block[23];
        q.alpha = q.fade > 0.001f ? std::min(1.0f, block[19] / q.fade) : 1.0f;

        if (g_element_fade < 0) g_element_fade = q.fade;

        uint64_t part = key;
        for (float v : {uv0[0], uv0[1], uv1[0], uv1[1]}) part = mix(part, v, 8192);
        q.part = part;
        // Icons are faint near the window's border, by their corners' colour: made as if they were not.
        const bool faint = icons && colour[3] > 0.05f && most[3] - colour[3] < 0.01f;
        const float gain = faint ? 1 / std::min(1.0f, colour[3]) : 1;
        if (faint) q.alpha *= std::min(1.0f, colour[3]), colour[3] = 1;
        uint64_t look = part;
        for (float v : colour) look = mix(look, v, 64);
        for (int k : {16, 17, 18, 20, 21, 22, 24, 25, 26}) look = mix(look, block[k], 64);
        auto known = g_parts.find(part);
        const bool made = known != g_parts.end() &&
                          std::find(known->second.looks.begin(), known->second.looks.end(), look) != known->second.looks.end();
        q.picture = made ? look : known != g_parts.end() && !known->second.looks.empty() ? known->second.looks.back() : 0;
        // Not while the element fades. Some small parts are never opaque: an objective's area.
        const bool small = std::fabs(uv1[0] - uv0[0]) * float(x.width) < 400 && q.right - q.left < 400 && block[19] > 0.02f;
        const bool shown = small ? g_element_fade > 0.99f : q.fade > 0.99f && q.alpha > 0.99f;
        if (!made && !stale && !g_failed && shown && (known == g_parts.end() || known->second.looks.size() < kLooks)) {
            Pending* free = free_pending();
            // The part's own size in texels; small ones enlarged by the game's sampler.
            const float wide = std::fabs(uv1[0] - uv0[0]) * float(x.width), high = std::fabs(uv1[1] - uv0[1]) * float(x.height);
            const float by = std::max(wide, high) >= 256 ? 1.0f : 4.0f;
            const int width = std::clamp(int(std::lround(wide * by)), 1, int(kSide)), height = std::clamp(int(std::lround(high * by)), 1, int(kSide));
            if (g_pictures >= kMostPictures) g_parts.clear(), g_pictures = 0;  // made again as they are drawn
            if (free && draw_picture(cb, mode, indexed, c, shaders, vs, fs, layout, q, quad, gain, mask, width, height, free->copy)) {
                free->id = look, free->spot = false;
                g_parts[part].looks.push_back(look), g_pictures++;
                q.picture = look;
                log("nvn: ui quads: picture %zu, %dx%d of texture %llx (%ux%u), part %llx", g_pictures, width, height,
                    (unsigned long long)texture, x.width, x.height, (unsigned long long)part);
            }
        }
        g_counts.quads++, g_counts.no_picture += !q.picture;
        g_quads.quads.push_back(q);
    }
}

void ui_quads_present() {
    if (!g_watched) return;
    for (Pending& p : g_pending)
        if (readback_done(p.copy)) {
            UiPicture out;
            out.id = p.id, out.width = p.copy.width, out.height = p.copy.height;
            out.texels.assign(p.copy.texels, p.copy.texels + size_t(out.width) * out.height);
            p.copy.busy = false;
            if (p.spot) g_watch.spot_picture(std::move(out));
            else g_watch.picture(std::move(out));
        }
    {
        std::lock_guard lk(g_lock);
        for (uint64_t id : g_forget)
            for (auto it = g_parts.begin(); it != g_parts.end(); ++it)
                if (std::erase(it->second.looks, id)) {
                    g_pictures--;
                    if (it->second.looks.empty()) g_parts.erase(it);
                    break;
                }
        g_forget.clear();
    }
    g_watch.frame(g_quads);
    g_quads.quads.clear(), g_quads.spot.clear(), g_quads.has_view = g_quads.has_border = false;
    g_element_fade = -1;
}

}  // namespace nx::nvn
