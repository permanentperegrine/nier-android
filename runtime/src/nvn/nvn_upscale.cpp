// The 3D scene made larger with FSR 1 instead of a linear blit (NX_UPSCALE; nvn_upscale.h).
// NieR draws its scene into a corner of its targets, as large as its dynamic resolution says. After the last effect, tone
// mapped, it copies that corner into the window texture with nvnCommandBufferCopyTextureToTexture, scaled, and draws the
// interface over it at full size. That copy is taken here: EASU into `Middle`, then RCAS into the window texture
// (tools/shaders/upscale), so only the scene goes through it and text stays as it is.
#include "nvn_upscale.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <utility>

#include "nvn_live_settings.h"
#include "nvn_vk.h"

namespace nx::nvn {

using namespace nx::vk;

namespace {

#include "nvn_upscale_spirv.inc"

constexpr float kEdges = 2.0f;  // Qualcomm's sharpness for its shader, where ours is 0 stops
constexpr VkFormat kMiddle = VK_FORMAT_A2B10G10R10_UNORM_PACK32;

struct Push {
    float map[4], rect[4], size[4];  // tools/shaders/upscale/common.glsl
};

struct Pipelines {
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkShaderModule vertex = VK_NULL_HANDLE, easu = VK_NULL_HANDLE, rcas = VK_NULL_HANDLE, sgsr = VK_NULL_HANDLE;
    std::map<std::pair<VkShaderModule, VkFormat>, VkPipeline> made;
    bool ok = false;
};

float sharpness() {  // in stops: 0 the most. FSR's own 0.2 made edges harder than a true 1080p picture has them
    static const float v = [] {
        const char* e = std::getenv("NX_UPSCALE_SHARP");
        return std::exp2(-(e ? std::clamp(float(std::atof(e)), 0.0f, 4.0f) : 0.6f));
    }();
    return v;
}

template <size_t N>
VkShaderModule module(const uint32_t (&code)[N]) {
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = sizeof code, ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    return p_vkCreateShaderModule(vk_device(), &ci, nullptr, &m) == VK_SUCCESS ? m : VK_NULL_HANDLE;
}

Pipelines& pipelines() {
    static Pipelines& p = *[] {
        auto* n = new Pipelines;
        VkDevice d = vk_device();
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        if (p_vkCreateSampler(d, &si, nullptr, &n->sampler) != VK_SUCCESS) return n;
        VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, &n->sampler};
        VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        li.bindingCount = 1, li.pBindings = &b;
        if (p_vkCreateDescriptorSetLayout(d, &li, nullptr, &n->set_layout) != VK_SUCCESS) return n;
        VkPushConstantRange push{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
        VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pi.setLayoutCount = 1, pi.pSetLayouts = &n->set_layout;
        pi.pushConstantRangeCount = 1, pi.pPushConstantRanges = &push;
        if (p_vkCreatePipelineLayout(d, &pi, nullptr, &n->layout) != VK_SUCCESS) return n;
        n->vertex = module(kUpscaleVertex), n->easu = module(kUpscaleEasu), n->rcas = module(kUpscaleRcas), n->sgsr = module(kUpscaleSgsr);
        n->ok = n->vertex && n->easu && n->rcas && n->sgsr;
        return n;
    }();
    return p;
}

VkPipeline pipeline(VkShaderModule fragment, VkFormat target) {
    Pipelines& p = pipelines();
    if (!p.ok) return VK_NULL_HANDLE;
    auto [it, fresh] = p.made.try_emplace({fragment, target}, VkPipeline(VK_NULL_HANDLE));
    if (!fresh) return it->second;
    VkPipelineShaderStageCreateInfo stages[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO},
                                                 {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT, stages[0].module = p.vertex, stages[0].pName = "main";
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
    ci.layout = p.layout;
    if (p_vkCreateGraphicsPipelines(vk_device(), VK_NULL_HANDLE, 1, &ci, nullptr, &it->second) != VK_SUCCESS) {
        log("nvn/vk: upscaling pipeline (format %d) failed", int(target));
        it->second = VK_NULL_HANDLE;
    }
    return it->second;
}

// What lies between EASU and RCAS, one for each size of the window texture (a game has one or two; kept for good).
GpuImage* middle(uint32_t w, uint32_t h) {
    static std::map<std::pair<uint32_t, uint32_t>, GpuImage> made;
    auto it = made.find({w, h});
    if (it != made.end()) return it->second.view ? &it->second : nullptr;
    if (made.size() >= 4) return nullptr;
    GpuImage& img = made[{w, h}];
    VkDevice d = vk_device();
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = kMiddle, ci.extent = {w, h, 1};
    ci.mipLevels = ci.arrayLayers = 1, ci.samples = VK_SAMPLE_COUNT_1_BIT, ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (p_vkCreateImage(d, &ci, nullptr, &img.image) != VK_SUCCESS) return nullptr;
    VkMemoryRequirements req{};
    p_vkGetImageMemoryRequirements(d, img.image, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size, ai.memoryTypeIndex = memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (p_vkAllocateMemory(d, &ai, nullptr, &img.memory) != VK_SUCCESS) return nullptr;
    if (p_vkBindImageMemory(d, img.image, img.memory, 0) != VK_SUCCESS) return nullptr;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = img.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = kMiddle;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (p_vkCreateImageView(d, &vi, nullptr, &img.view) != VK_SUCCESS) return img.view = VK_NULL_HANDLE, nullptr;
    img.format = kMiddle, img.width = w, img.height = h;
    return &img;
}

// Everything before is done with the image, and everything after sees what was written. Its contents are lost with `fresh`.
void barrier(VkCommandBuffer cb, GpuImage& img, bool fresh) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = fresh ? VK_IMAGE_LAYOUT_UNDEFINED : img.layout, b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img.image, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                           nullptr, 1, &b);
    img.layout = VK_IMAGE_LAYOUT_GENERAL;
}

// All of `to` drawn with `pipe`, reading `from`.
void draw(VkCommandBuffer cb, VkPipeline pipe, const GpuImage& from, GpuImage& to, const Push& push) {
    Pipelines& p = pipelines();
    VkDescriptorSet set = descriptor_set(p.set_layout);
    VkDescriptorImageInfo ii{p.sampler, from.view, from.layout};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = set, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w.pImageInfo = &ii;
    p_vkUpdateDescriptorSets(vk_device(), 1, &w, 0, nullptr);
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
    p_vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    p_vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p.layout, 0, 1, &set, 0, nullptr);
    p_vkCmdPushConstants(cb, p.layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof push, &push);
    p_vkCmdSetViewport(cb, 0, 1, &vp);
    p_vkCmdSetScissor(cb, 0, 1, &all);
    p_vkCmdDraw(cb, 3, 1, 0, 0);
    if (render_pass_objects()) p_vkCmdEndRenderPass(cb);
    else p_vkCmdEndRendering(cb);
    barrier(cb, to, false);
}

bool plain(const GpuImage& i) {
    return i.view && i.levels == 1 && i.layers == 1 && i.view_type == VK_IMAGE_VIEW_TYPE_2D && i.aspect == VK_IMAGE_ASPECT_COLOR_BIT;
}

}  // namespace

bool upscale_wanted(const UpscaleCopy& c) {
    const bool whole = c.to[0] == 0 && c.to[1] == 0 && c.to[2] == int32_t(c.to_width) && c.to[3] == int32_t(c.to_height);
    const bool within = c.from[0] >= 0 && c.from[1] >= 0 && c.from[0] + c.from[2] <= int32_t(c.from_width) &&
                        c.from[1] + c.from[3] <= int32_t(c.from_height);
    return c.from_format == VK_FORMAT_B10G11R11_UFLOAT_PACK32 && c.to_format == VK_FORMAT_R8G8B8A8_UNORM && whole && within &&
           c.to[2] >= 960 && c.from[2] <= c.to[2] && c.from[3] <= c.to[3] && 4 * c.from[2] >= c.to[2] && 4 * c.from[3] >= c.to[3];
}

bool upscale_copy(VkCommandBuffer cb, GpuImage& src, const int32_t from[4], GpuImage& dst, const int32_t to[4], uint32_t flags) {
    const int mode = live(Live::Upscale);
    if (!mode || &src == &dst || !plain(src) || !plain(dst)) return false;
    UpscaleCopy c{src.format, dst.format, src.width, src.height, dst.width, dst.height, {}, {}};
    std::copy_n(from, 4, c.from), std::copy_n(to, 4, c.to);
    if (!upscale_wanted(c)) return false;
    // At full resolution there is nothing to enlarge. It is sharpened all the same, or the picture would change its look
    // whenever the dynamic resolution gets there.
    const bool same_size = from[2] == to[2] && from[3] == to[3], one_pass = mode == 3;
    const bool sharpen = mode == 1 || (one_pass && same_size);  // with RCAS
    if (same_size && !sharpen) return false;
    GpuImage* mid = sharpen && !same_size ? middle(dst.width, dst.height) : nullptr;
    VkPipeline easu = same_size ? VK_NULL_HANDLE : pipeline(one_pass ? pipelines().sgsr : pipelines().easu, sharpen ? kMiddle : dst.format);
    VkPipeline rcas = sharpen ? pipeline(pipelines().rcas, dst.format) : VK_NULL_HANDLE;
    if ((!same_size && !easu) || (sharpen && !rcas) || (sharpen && !same_size && !mid)) {
        static bool logged = false;
        if (!std::exchange(logged, true)) log("nvn/vk: upscaling unavailable: the game's own copy");
        return false;
    }
    transition(cb, src, src.rendered ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    Push scene{};
    for (int k = 0; k < 2; k++) {
        const float scale = float(from[2 + k]) / float(to[2 + k]);
        const bool mirrored = flags & (4u << k);
        scene.map[k] = mirrored ? -scale : scale;
        scene.map[2 + k] = float(from[k]) + (mirrored ? float(from[2 + k]) : 0.0f) - 0.5f;
        scene.rect[k] = float(from[k]), scene.rect[2 + k] = float(from[k] + from[2 + k] - 1);
    }
    scene.size[0] = 1.0f / float(src.width), scene.size[1] = 1.0f / float(src.height), scene.size[2] = sharpness();
    const bool marks = gpu_trail_active();
    if (same_size) {
        if (marks) gpu_trail_mark(cb, "upscaling: sharpening alone (RCAS)");
        draw(cb, rcas, src, dst, scene);
    } else {
        if (marks) gpu_trail_mark(cb, one_pass ? "upscaling (SGSR)" : sharpen ? "upscaling (EASU)" : "upscaling (EASU alone)");
        if (one_pass) scene.size[2] = kEdges * sharpness();
        draw(cb, easu, src, sharpen ? *mid : dst, scene);
        if (sharpen) {
            Push whole{{1, 1, -0.5f, -0.5f}, {0, 0, float(dst.width - 1), float(dst.height - 1)},
                       {1.0f / float(dst.width), 1.0f / float(dst.height), sharpness(), 0}};
            if (marks) gpu_trail_mark(cb, "upscaling: sharpening (RCAS)");
            draw(cb, rcas, *mid, dst, whole);
        }
    }
    if (marks) gpu_trail_mark(cb, "after the upscaling");
    pass_mark_written(0);  // the next draw binds everything again
    static int logged_mode = 0;
    if (std::exchange(logged_mode, mode) != mode)
        log("nvn: the scene is upscaled with %s, now %dx%d -> %dx%d", one_pass ? "SGSR 1" : sharpen ? "FSR 1" : "FSR 1 without its sharpening", from[2],
            from[3], to[2], to[3]);
    return true;
}

}  // namespace nx::nvn
