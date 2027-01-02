// The picture between two of the game's (NX_FRAME_GEN; nvn_framegen.h). The passes are in tools/shaders/framegen.
#include "nvn_framegen.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <utility>

#include "nvn_live_settings.h"
#include "nvn_vk.h"

namespace nx::nvn {

using namespace nx::vk;

namespace {

#include "nvn_framegen_spirv.inc"

constexpr VkFormat kColor = VK_FORMAT_R8G8B8A8_UNORM, kScene = VK_FORMAT_A2B10G10R10_UNORM_PACK32,
                   kFacts = VK_FORMAT_R16G16_SFLOAT, kMoves = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr uint32_t kInputs = 6;
// The unit of all movements is a texel of the quarter-size pictures, 4 pixels.
constexpr float kReach = 6;      // of the first search, in texels of the smallest pictures: 6 * 8 * 4 = 192 pixels a frame
constexpr float kCut = 0.065f;   // the smallest pictures differ by more, matched as well as they can be: another place (0.04 in fast turns)
constexpr float kStray = 0.0015f;  // what a movement must fit better for each unit that it is off those around it

struct Push {
    float size[4], how[4], more[4];  // tools/shaders/framegen/common.glsl
};

enum Shader { Scene, Facts, Half, Search, Refine, Calm, Aim, Whole, Plan, Between, kShaders };

struct Pipelines {
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline made[kShaders] = {};
    bool ok = false;
};

VkPipeline make_pipeline(VkPipelineLayout layout, VkShaderModule vertex, const uint32_t* code, size_t bytes, VkFormat target) {
    VkDevice d = vk_device();
    VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    mi.codeSize = bytes, mi.pCode = code;
    VkShaderModule fragment = VK_NULL_HANDLE;
    if (p_vkCreateShaderModule(d, &mi, nullptr, &fragment) != VK_SUCCESS) return VK_NULL_HANDLE;
    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                 {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT, stages[0].module = vertex, stages[0].pName = "main";
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, stages[1].module = fragment, stages[1].pName = "main";
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    VkPipelineColorBlendAttachmentState att{};
    att.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1, cb.pAttachments = &att;
    const VkDynamicState dynamic[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2, dy.pDynamicStates = dynamic;
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1, ri.pColorAttachmentFormats = &target;
    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    ci.pNext = &ri;
    if (render_pass_objects()) ci.pNext = nullptr, ci.renderPass = compatible_render_pass(1, &target, VK_FORMAT_UNDEFINED);
    ci.stageCount = 2, ci.pStages = stages;
    ci.pVertexInputState = &vi, ci.pInputAssemblyState = &ia, ci.pViewportState = &vp, ci.pRasterizationState = &rs;
    ci.pMultisampleState = &ms, ci.pDepthStencilState = &ds, ci.pColorBlendState = &cb, ci.pDynamicState = &dy;
    ci.layout = layout;
    VkPipeline out = VK_NULL_HANDLE;
    if (p_vkCreateGraphicsPipelines(d, VK_NULL_HANDLE, 1, &ci, nullptr, &out) != VK_SUCCESS) out = VK_NULL_HANDLE;
    p_vkDestroyShaderModule(d, fragment, nullptr);
    return out;
}

Pipelines& pipelines() {
    static Pipelines& p = *[] {
        auto* n = new Pipelines;
        VkDevice d = vk_device();
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (p_vkCreateSampler(d, &si, nullptr, &n->sampler) != VK_SUCCESS) return n;
        VkSampler same[kInputs];
        std::fill(std::begin(same), std::end(same), n->sampler);
        VkDescriptorSetLayoutBinding b[kInputs] = {};
        for (uint32_t k = 0; k < kInputs; k++)
            b[k] = {k, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, &same[k]};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = kInputs, li.pBindings = b;
        if (p_vkCreateDescriptorSetLayout(d, &li, nullptr, &n->set_layout) != VK_SUCCESS) return n;
        VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pi.setLayoutCount = 1, pi.pSetLayouts = &n->set_layout;
        pi.pushConstantRangeCount = 1, pi.pPushConstantRanges = &push;
        if (p_vkCreatePipelineLayout(d, &pi, nullptr, &n->layout) != VK_SUCCESS) return n;
        VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        mi.codeSize = sizeof kFgCover, mi.pCode = kFgCover;
        VkShaderModule vertex = VK_NULL_HANDLE;
        if (p_vkCreateShaderModule(d, &mi, nullptr, &vertex) != VK_SUCCESS) return n;
        const struct { const uint32_t* code; size_t bytes; VkFormat target; } all[kShaders] = {
            {kFgScene, sizeof kFgScene, kScene},    {kFgFacts, sizeof kFgFacts, kFacts}, {kFgHalf, sizeof kFgHalf, kFacts},
            {kFgSearch, sizeof kFgSearch, kMoves},  {kFgRefine, sizeof kFgRefine, kMoves}, {kFgCalm, sizeof kFgCalm, kMoves},
            {kFgAim, sizeof kFgAim, kMoves},
            {kFgWhole, sizeof kFgWhole, kMoves}, {kFgPlan, sizeof kFgPlan, kMoves},   {kFgBetween, sizeof kFgBetween, kColor}};
        n->ok = true;
        for (int k = 0; k < kShaders; k++) {
            n->made[k] = make_pipeline(n->layout, vertex, all[k].code, all[k].bytes, all[k].target);
            n->ok = n->ok && n->made[k];
        }
        p_vkDestroyShaderModule(d, vertex, nullptr);
        log(n->ok ? "nvn/vk: frame generation: pipelines ready" : "nvn/vk: frame generation unavailable: a pipeline failed");
        return n;
    }();
    return p;
}

// What is kept of a finished picture until the next one.
struct Kept {
    GpuImage facts, half[3];  // a quarter of its size, and three times half of that
    VkImage picture = VK_NULL_HANDLE;
    uint64_t texture = 0;
};

struct Images {
    uint32_t w = 0, h = 0;  // of the window texture
    GpuImage scene, raw[4], moves[5], whole, plan, out;  // raw: before calm.frag; moves: the last is of the picture in between
    Kept kept[2];
    bool ok = false;
} g;
VkImage g_scene_of = VK_NULL_HANDLE;  // the picture that g.scene was taken of
int g_last = -1;                      // in g.kept; -1: none before the next picture
bool g_paused = false;
bool g_moves_known = false;           // g.moves[3] holds those of the pictures before

bool make(GpuImage& img, VkFormat format, uint32_t w, uint32_t h) {
    VkDevice d = vk_device();
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = format, ci.extent = {w, h, 1};
    ci.mipLevels = ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT, ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (p_vkCreateImage(d, &ci, nullptr, &img.image) != VK_SUCCESS) return false;
    VkMemoryRequirements req{};
    p_vkGetImageMemoryRequirements(d, img.image, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size, ai.memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (p_vkAllocateMemory(d, &ai, nullptr, &img.memory) != VK_SUCCESS) return false;
    if (p_vkBindImageMemory(d, img.image, img.memory, 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = img.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = format;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (p_vkCreateImageView(d, &vi, nullptr, &img.view) != VK_SUCCESS) return false;
    img.format = format, img.width = w, img.height = h;
    return true;
}

// The images for pictures of w x h. Made once: a game has one window size; for another one there is no frame generation.
bool images(uint32_t w, uint32_t h) {
    if (g.w) return g.ok && g.w == w && g.h == h;
    g.w = w, g.h = h;
    uint32_t sw[4] = {(w + 3) / 4}, sh[4] = {(h + 3) / 4};
    for (int k = 1; k < 4; k++) sw[k] = (sw[k - 1] + 1) / 2, sh[k] = (sh[k - 1] + 1) / 2;
    bool ok = make(g.scene, kScene, sw[0], sh[0]) && make(g.whole, kMoves, 1, 1) && make(g.out, kColor, w, h) &&
              make(g.moves[4], kMoves, sw[1], sh[1]) && make(g.plan, kMoves, sw[1], sh[1]);
    for (int k = 0; k < 4; k++) {
        const int of = std::max(3 - k, 1);
        ok = ok && make(g.raw[k], kMoves, sw[of], sh[of]) && make(g.moves[k], kMoves, sw[of], sh[of]);
    }
    for (Kept& k : g.kept) {
        ok = ok && make(k.facts, kFacts, sw[0], sh[0]);
        for (int i = 0; i < 3; i++) ok = ok && make(k.half[i], kFacts, sw[i + 1], sh[i + 1]);
    }
    if (!ok) log("nvn/vk: frame generation unavailable: no memory for its pictures");
    return g.ok = ok;
}

void barrier(VkCommandBuffer cb, GpuImage& img, bool before) {  // before it is drawn (what it held is lost), or after
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = before ? 0 : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b.dstAccessMask = before ? VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT;
    b.oldLayout = before ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.image, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    const VkPipelineStageFlags read = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, write = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    p_vkCmdPipelineBarrier(cb, before ? read | write : write, before ? write : read, 0, 0, nullptr, 0, nullptr, 1, &b);
    img.layout = VK_IMAGE_LAYOUT_GENERAL;
}

void draw(VkCommandBuffer cb, Shader shader, GpuImage& to, std::initializer_list<const GpuImage*> from, Push push) {
    Pipelines& p = pipelines();
    push.size[0] = 1.0f / float(to.width), push.size[1] = 1.0f / float(to.height);
    push.size[2] = 1.0f / float(g.scene.width), push.size[3] = 1.0f / float(g.scene.height);
    VkDescriptorSet set = descriptor_set(p.set_layout);
    VkDescriptorImageInfo ii[kInputs];
    VkWriteDescriptorSet w[kInputs];
    for (uint32_t k = 0; k < kInputs; k++) {  // the ones that the shader does not have: the first again
        const GpuImage& i = k < from.size() ? **(from.begin() + k) : **from.begin();
        ii[k] = {p.sampler, i.view, i.layout};
        w[k] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w[k].dstSet = set, w[k].dstBinding = k, w[k].descriptorCount = 1;
        w[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[k].pImageInfo = &ii[k];
    }
    p_vkUpdateDescriptorSets(vk_device(), kInputs, w, 0, nullptr);
    barrier(cb, to, true);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}, none{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = to.view, color.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    const VkExtent2D extent{to.width, to.height};
    if (render_pass_objects()) {
        begin_render_pass(cb, 1, &to.format, &color, VK_FORMAT_UNDEFINED, none, none, extent);
    } else {
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = {{0, 0}, extent}, ri.layerCount = 1, ri.colorAttachmentCount = 1, ri.pColorAttachments = &color;
        p_vkCmdBeginRendering(cb, &ri);
    }
    const VkViewport vp{0, 0, float(extent.width), float(extent.height), 0, 1};
    const VkRect2D all{{0, 0}, extent};
    p_vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p.made[shader]);
    p_vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p.layout, 0, 1, &set, 0, nullptr);
    p_vkCmdPushConstants(cb, p.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
    p_vkCmdSetViewport(cb, 0, 1, &vp);
    p_vkCmdSetScissor(cb, 0, 1, &all);
    p_vkCmdDraw(cb, 3, 1, 0, 0);
    if (render_pass_objects()) p_vkCmdEndRenderPass(cb);
    else p_vkCmdEndRendering(cb);
    barrier(cb, to, false);
}

// The GPU's time for one picture and its parts, read some frames later.
struct Clock {
    static constexpr uint32_t kSlots = 8, kMarks = 5;
    VkQueryPool pool = VK_NULL_HANDLE;
    double period_ns = 0;
    FramegenTimes sum;
    double lately = 0;
    uint32_t next = 0, n = 0, mark = 0;
    bool used[kSlots] = {};

    void begin(VkCommandBuffer cb) {
        if (!pool && period_ns == 0) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = kMarks * kSlots;
            VkPhysicalDeviceProperties props{};
            p_vkGetPhysicalDeviceProperties(vk_physical(), &props);
            period_ns = std::max(props.limits.timestampPeriod, 0.001f);
            if (p_vkCreateQueryPool(vk_device(), &qi, nullptr, &pool) != VK_SUCCESS) pool = VK_NULL_HANDLE;
        }
        if (!pool) return;
        uint64_t t[kMarks] = {};
        if (used[next] && p_vkGetQueryPoolResults(vk_device(), pool, kMarks * next, kMarks, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS &&
            t[4] > t[0] && t[4] - t[0] < 1'000'000'000) {
            auto ms = [&](int a, int b) { return t[b] > t[a] ? double(t[b] - t[a]) * period_ns / 1e6 : 0.0; };
            sum.keep += ms(0, 1), sum.moves += ms(1, 2), sum.draw += ms(2, 3), sum.show += ms(3, 4), n++;
            lately = lately ? 0.9 * lately + 0.1 * ms(0, 4) : ms(0, 4);
        }
        used[next] = false;
        p_vkCmdResetQueryPool(cb, pool, kMarks * next, kMarks);
        mark = 0;
        stamp(cb);
    }
    // Each once all before it is done: what is measured is this work alone.
    void stamp(VkCommandBuffer cb) {
        if (!pool || mark >= kMarks) return;
        p_vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool, kMarks * next + mark++);
        if (mark == kMarks) used[next] = true, next = (next + 1) % kSlots;
    }
} g_clock;

bool plain(const GpuImage& i) {
    return i.view && i.levels == 1 && i.layers == 1 && i.view_type == VK_IMAGE_VIEW_TYPE_2D && i.aspect == VK_IMAGE_ASPECT_COLOR_BIT;
}

}  // namespace

bool framegen_on() {
    static bool failed = false;
    return live(Live::FrameGen) != 0 && !failed && !(failed = !pipelines().ok);
}

bool framegen_is_scene(uint32_t from_format, const GpuImage& dst, const int32_t to[4]) {
    return from_format == VK_FORMAT_B10G11R11_UFLOAT_PACK32 && dst.format == VK_FORMAT_R8G8B8A8_UNORM && plain(dst) &&
           dst.width >= 960 && to[0] == 0 && to[1] == 0 && to[2] == int32_t(dst.width) && to[3] == int32_t(dst.height);
}

void framegen_scene(VkCommandBuffer cb, GpuImage& dst) {
    if (g_paused || !images(dst.width, dst.height)) return;
    transition(cb, dst, VK_IMAGE_LAYOUT_GENERAL);
    draw(cb, Scene, g.scene, {&dst}, {});
    pass_mark_written(0);  // the next draw binds everything again
    g_scene_of = dst.image;
}

bool framegen_ready(const GpuImage& picture, uint64_t* before) {
    if (g_last < 0 || !g_scene_of || g_scene_of != picture.image || g.kept[g_last].picture == picture.image) return false;
    *before = g.kept[g_last].texture;
    return true;
}

void framegen_keep(VkCommandBuffer cb, GpuImage& picture, uint64_t texture) {
    if (!g_scene_of || g_scene_of != picture.image) return framegen_forget();
    g_scene_of = VK_NULL_HANDLE;
    g_last = g_last == 0 ? 1 : 0;
    Kept& k = g.kept[g_last];
    k.picture = picture.image, k.texture = texture;
    transition(cb, picture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    draw(cb, Facts, k.facts, {&picture, &g.scene}, {});
    const GpuImage* from = &k.facts;
    for (GpuImage& h : k.half) draw(cb, Half, h, {from}, {}), from = &h;
}

GpuImage* framegen_between(VkCommandBuffer cb, GpuImage& before, GpuImage& picture, float phase) {
    if (g_last < 0 || !plain(before) || !plain(picture) || g.kept[g_last].picture != picture.image ||
        g.kept[g_last ^ 1].picture != before.image)
        return nullptr;
    transition(cb, before, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    transition(cb, picture, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    g_clock.stamp(cb);  // framegen_keep is done
    const Kept &is = g.kept[g_last], &was = g.kept[g_last ^ 1];
    // Where each part of this picture came from (at 1: seen from this picture, so that nothing in it is left out). The smallest
    // pictures decide the large movements, and a plain area takes those of what is around it.
    draw(cb, Search, g.raw[0], {&is.half[2], &was.half[2]}, {{}, {1, kReach, 0.01f}, {8}});
    draw(cb, Calm, g.moves[0], {&g.raw[0]}, {});
    const float known = g_moves_known ? 1.0f : 0.0f;
    const GpuImage* old = g_moves_known ? &g.moves[3] : &g.moves[0];
    draw(cb, Refine, g.raw[1], {&is.half[1], &was.half[1], &g.moves[0], old}, {{}, {1, 2, kStray, known}, {4, 2, 0}});
    draw(cb, Calm, g.moves[1], {&g.raw[1]}, {});
    draw(cb, Refine, g.raw[2], {&is.half[0], &was.half[0], &g.moves[1], old}, {{}, {1, 1, kStray, known}, {1, 1, 0}});
    draw(cb, Calm, g.moves[2], {&g.raw[2]}, {});
    draw(cb, Refine, g.raw[3], {&is.facts, &was.facts, &g.moves[2], old}, {{}, {1, 1, kStray, 0}, {1, 0.25f, 1}});
    draw(cb, Calm, g.moves[3], {&g.raw[3]}, {});
    g_moves_known = true;
    draw(cb, Aim, g.moves[4], {&is.facts, &was.facts, &g.moves[3], &g.moves[0]}, {{}, {phase, 0.01f, 0.1f}, {4, 8}});
    draw(cb, Whole, g.whole, {&g.moves[0], &is.half[2]}, {});
    draw(cb, Plan, g.plan, {&g.moves[4], &is.half[0], &was.half[0], &g.whole}, {{}, {phase, kCut, 0.5f}, {}});
    g_clock.stamp(cb);
    draw(cb, Between, g.out, {&picture, &before, &g.plan, &is.facts, &was.facts, &g.whole}, {{}, {phase, kCut, 0.5f}, {}});
    g_clock.stamp(cb);
    return &g.out;
}

void framegen_pause(bool on) { g_paused = on; }
void framegen_forget() { g_last = -1, g_scene_of = VK_NULL_HANDLE, g_moves_known = false; }

void framegen_clock_begin(VkCommandBuffer cb) { g_clock.begin(cb); }
void framegen_clock_end(VkCommandBuffer cb) { g_clock.stamp(cb); }
double framegen_gpu_ms() { return g_clock.lately; }

static std::atomic<bool> g_room{false};
void framegen_has_room(bool on) { g_room.store(on, std::memory_order_relaxed); }
bool framegen_has_room() { return g_room.load(std::memory_order_relaxed); }

FramegenTimes framegen_take_times() {
    FramegenTimes t = g_clock.sum;
    const double n = std::max(g_clock.n, 1u);
    t.keep /= n, t.moves /= n, t.draw /= n, t.show /= n;
    g_clock.sum = {}, g_clock.n = 0;
    return t;
}

}  // namespace nx::nvn
