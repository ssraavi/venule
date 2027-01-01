// Venule's Vulkan renderer for Blood's ui on Linux: the pipelines, the
// descriptor sets and the buffers shaders.wgsl.inc reads. See vk_linux.h.
#define _POSIX_C_SOURCE 200809L
#include "vk_linux.h"

#if UI_LINUX_HAS_VULKAN
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shaders_spv_linux.h"

static VkDescriptorSetLayout make_dsl(
    UiGpu *g, const VkDescriptorSetLayoutBinding *b, uint32_t n) {
    VkDescriptorSetLayoutCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount = n,
        .pBindings = b,
    };
    VkDescriptorSetLayout out = VK_NULL_HANDLE;
    vk_ui_check(g, vk_ui_vkCreateDescriptorSetLayout(
                       g->device, &ci, NULL, &out));
    return out;
}

static VkPipelineLayout make_pl(
    UiGpu *g, const VkDescriptorSetLayout *sets, uint32_t n) {
    VkPipelineLayoutCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = n,
        .pSetLayouts = sets,
    };
    VkPipelineLayout out = VK_NULL_HANDLE;
    vk_ui_check(g, vk_ui_vkCreatePipelineLayout(g->device, &ci, NULL, &out));
    return out;
}

// Group 0 of shaders.wgsl.inc for every pipeline, group 1 for images.
static bool make_layouts(UiGpu *g) {
    const VkShaderStageFlags both =
        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    const VkShaderStageFlags fs = VK_SHADER_STAGE_FRAGMENT_BIT;
    const VkDescriptorType sb = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    VkDescriptorSetLayoutBinding frame[10] = {
        { 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, both, NULL },
        { 1, sb, 1, both, NULL },
        { 2, sb, 1, both, NULL },
        { 3, sb, 1, both, NULL },
        { 4, sb, 1, both, NULL },
        { 5, sb, 1, both, NULL },
        { 6, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, fs, NULL },
        { 7, VK_DESCRIPTOR_TYPE_SAMPLER, 1, fs, NULL },
        { 8, sb, 1, both, NULL },
        { 9, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, fs, NULL },
    };
    VkDescriptorSetLayoutBinding image[2] = {
        { 0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, fs, NULL },
        { 1, VK_DESCRIPTOR_TYPE_SAMPLER, 1, fs, NULL },
    };
    g->frame_dsl = make_dsl(g, frame, 10);
    g->image_dsl = make_dsl(g, image, 2);
    if (!g->frame_dsl || !g->image_dsl) return false;
    VkDescriptorSetLayout sets[2] = { g->frame_dsl, g->image_dsl };
    g->frame_pl = make_pl(g, sets, 1);
    g->image_pl = make_pl(g, sets, 2);
    return g->frame_pl && g->image_pl;
}

// One colour target cleared each frame, left ready to present or to read.
static bool make_pass(UiGpu *g) {
    VkAttachmentDescription at = {
        .format = g->format,
        .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
        .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
        .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .finalLayout = g->headless ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                                   : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
    };
    VkAttachmentReference ref = {
        0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
    };
    VkSubpassDescription sub = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS,
        .colorAttachmentCount = 1,
        .pColorAttachments = &ref,
    };
    VkSubpassDependency dep = {
        .srcSubpass = VK_SUBPASS_EXTERNAL,
        .dstSubpass = 0,
        .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
    };
    VkRenderPassCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &at,
        .subpassCount = 1,
        .pSubpasses = &sub,
        .dependencyCount = 1,
        .pDependencies = &dep,
    };
    return vk_ui_check(g, vk_ui_vkCreateRenderPass(
                              g->device, &ci, NULL, &g->pass));
}

// Premultiplied source-over, or the vibrancy hole punch that only darkens
// the destination by the source's alpha.
static VkPipeline make_pso(
    UiGpu *g, VkPipelineLayout pl, const char *vs, const char *fs,
    bool punch) {
    VkPipelineShaderStageCreateInfo st[2] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_VERTEX_BIT,
          .module = g->shader,
          .pName = vs },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
          .module = g->shader,
          .pName = fs },
    };
    VkPipelineVertexInputStateCreateInfo vin = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
    };
    VkPipelineInputAssemblyStateCreateInfo ia = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
        .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    VkPipelineViewportStateCreateInfo vp = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1,
        .scissorCount = 1,
    };
    VkPipelineRasterizationStateCreateInfo rs = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
        .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE,
        .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
        .lineWidth = 1.0f,
    };
    VkPipelineMultisampleStateCreateInfo ms = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
        .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    VkBlendFactor src = punch ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
    VkPipelineColorBlendAttachmentState blend = {
        .blendEnable = VK_TRUE,
        .srcColorBlendFactor = src,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = src,
        .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = 0xFu,
    };
    VkPipelineColorBlendStateCreateInfo cb = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
        .attachmentCount = 1,
        .pAttachments = &blend,
    };
    VkDynamicState dyn[2] = {
        VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR
    };
    VkPipelineDynamicStateCreateInfo ds = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
        .dynamicStateCount = 2,
        .pDynamicStates = dyn,
    };
    VkGraphicsPipelineCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
        .stageCount = 2,
        .pStages = st,
        .pVertexInputState = &vin,
        .pInputAssemblyState = &ia,
        .pViewportState = &vp,
        .pRasterizationState = &rs,
        .pMultisampleState = &ms,
        .pColorBlendState = &cb,
        .pDynamicState = &ds,
        .layout = pl,
        .renderPass = g->pass,
    };
    VkPipeline out = VK_NULL_HANDLE;
    vk_ui_check(g, vk_ui_vkCreateGraphicsPipelines(
                       g->device, VK_NULL_HANDLE, 1, &ci, NULL, &out));
    return out;
}

bool vk_ui_make_pipelines(UiGpu *g) {
    VkShaderModuleCreateInfo si = {
        .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize = sizeof(ui_shaders_spv),
        .pCode = ui_shaders_spv,
    };
    if (!vk_ui_check(g, vk_ui_vkCreateShaderModule(
                            g->device, &si, NULL, &g->shader)) ||
        !make_layouts(g) || !make_pass(g))
        return false;
    static const char *const entry[VK_UI_PSO_COUNT][2] = {
        { "quad_vs", "quad_fs" },     { "quad_vs", "vibrancy_fs" },
        { "glyph_vs", "glyph_fs" },   { "stroke_vs", "stroke_fs" },
        { "image_vs", "image_fs" },   { "tri_vs", "tri_fs" },
        { "glyph_vs", "color_glyph_fs" },
    };
    for (uint32_t i = 0; i < VK_UI_PSO_COUNT; i++) {
        bool image = i == VK_UI_PSO_IMAGE || i == VK_UI_PSO_COLOR_GLYPH;
        VkPipelineLayout pl = image ? g->image_pl : g->frame_pl;
        g->pso[i] = make_pso(
            g, pl, entry[i][0], entry[i][1], i == VK_UI_PSO_VIBRANCY);
        if (!g->pso[i]) return false;
    }
    return true;
}

static void write_buffer_desc(
    UiGpu *g, uint32_t binding, VkDescriptorType type, const VkUiBuffer *b) {
    VkDescriptorBufferInfo bi = { b->buf, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet w = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet = g->frame_set,
        .dstBinding = binding,
        .descriptorCount = 1,
        .descriptorType = type,
        .pBufferInfo = &bi,
    };
    vk_ui_vkUpdateDescriptorSets(g->device, 1, &w, 0, NULL);
}

void vk_ui_write_image_desc(
    UiGpu *g, VkDescriptorSet set, uint32_t binding, VkImageView view,
    VkSampler sampler) {
    VkDescriptorImageInfo ii = {
        sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    };
    VkWriteDescriptorSet w[2] = {
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
          .dstSet = set,
          .dstBinding = binding,
          .descriptorCount = 1,
          .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
          .pImageInfo = &ii },
        { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
          .dstSet = set,
          .dstBinding = binding + 1u,
          .descriptorCount = 1,
          .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER,
          .pImageInfo = &ii },
    };
    vk_ui_vkUpdateDescriptorSets(g->device, 2, w, 0, NULL);
}

static VkDescriptorPool make_pool(
    UiGpu *g, const VkDescriptorPoolSize *sizes, uint32_t n,
    uint32_t sets) {
    VkDescriptorPoolCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
        .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
        .maxSets = sets,
        .poolSizeCount = n,
        .pPoolSizes = sizes,
    };
    VkDescriptorPool out = VK_NULL_HANDLE;
    vk_ui_check(g, vk_ui_vkCreateDescriptorPool(g->device, &ci, NULL, &out));
    return out;
}

VkDescriptorSet vk_ui_alloc_set(
    UiGpu *g, VkDescriptorPool pool, VkDescriptorSetLayout dsl) {
    VkDescriptorSetAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
        .descriptorPool = pool,
        .descriptorSetCount = 1,
        .pSetLayouts = &dsl,
    };
    VkDescriptorSet out = VK_NULL_HANDLE;
    vk_ui_check(g, vk_ui_vkAllocateDescriptorSets(g->device, &ai, &out));
    return out;
}

static bool make_sampler(UiGpu *g, VkFilter filter, VkSampler *out) {
    VkSamplerCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
        .magFilter = filter,
        .minFilter = filter,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .maxLod = 32.0f,
    };
    return vk_ui_check(g, vk_ui_vkCreateSampler(g->device, &ci, NULL, out));
}

static bool make_instances(
    UiGpu *g, VkUiInstances *in, uint32_t cap, uint32_t stride,
    uint32_t binding) {
    in->cap = cap;
    in->stride = stride;
    in->binding = binding;
    in->cpu = calloc(cap, stride);
    if (!in->cpu || !vk_ui_make_buffer(
                        g, &in->gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        (VkDeviceSize)cap * stride))
        return false;
    write_buffer_desc(g, binding, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                      &in->gpu);
    return true;
}

bool vk_ui_make_resources(UiGpu *g) {
    VkDescriptorPoolSize fsz[4] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 6 },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1 },
        { VK_DESCRIPTOR_TYPE_SAMPLER, 1 },
    };
    // One set for each image, one for the new image while it replaces an
    // old one, and one for the colour atlas.
    const uint32_t image_sets = VK_UI_IMAGE_SLOTS + 2u;
    VkDescriptorPoolSize isz[2] = {
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, image_sets },
        { VK_DESCRIPTOR_TYPE_SAMPLER, image_sets },
    };
    g->frame_pool = make_pool(g, fsz, 4, 1);
    g->image_pool = make_pool(g, isz, 2, image_sets);
    if (!g->frame_pool || !g->image_pool) return false;
    g->frame_set = vk_ui_alloc_set(g, g->frame_pool, g->frame_dsl);
    const VkBufferUsageFlags ub = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    const VkBufferUsageFlags sb = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    VkDeviceSize atlas_bytes = (VkDeviceSize)UI_ATLAS_DIM * UI_ATLAS_DIM;
    if (!g->frame_set ||
        !make_sampler(g, VK_FILTER_NEAREST, &g->nearest) ||
        !make_sampler(g, VK_FILTER_LINEAR, &g->linear) ||
        !vk_ui_make_buffer(g, &g->uni, ub, sizeof(FrameUniforms)) ||
        !vk_ui_make_buffer(g, &g->target_px, ub, 2u * sizeof(float)) ||
        !vk_ui_make_buffer(g, &g->glyph_buf, sb,
                           (VkDeviceSize)VK_UI_GLYPHS * sizeof(GlyphInst)) ||
        !vk_ui_make_buffer(g, &g->clip_buf, sb,
                           (VkDeviceSize)VK_UI_CLIPS * sizeof(ClipRect)) ||
        !vk_ui_make_buffer(g, &g->atlas_stage,
                           VK_BUFFER_USAGE_TRANSFER_SRC_BIT, atlas_bytes))
        return false;
    write_buffer_desc(g, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, &g->uni);
    write_buffer_desc(g, 9, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                      &g->target_px);
    write_buffer_desc(g, 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                      &g->glyph_buf);
    write_buffer_desc(g, 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, &g->clip_buf);
    if (!make_instances(g, &g->quads, VK_UI_QUADS, sizeof(QuadInst), 1) ||
        !make_instances(g, &g->strokes, VK_UI_STROKES, sizeof(StrokeInst),
                        4) ||
        !make_instances(g, &g->imgs, VK_UI_IMAGE_INSTS, sizeof(ImageInst),
                        5) ||
        !make_instances(g, &g->tris, VK_UI_TRIS, sizeof(TriInst), 8))
        return false;
    // The atlas starts as zeros, as wgpu's textures do.
    VkImageUsageFlags au = VK_IMAGE_USAGE_SAMPLED_BIT |
                           VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (!vk_ui_make_image(g, &g->atlas, VK_FORMAT_R8_UNORM, UI_ATLAS_DIM,
                    UI_ATLAS_DIM, au))
        return false;
    memset(g->atlas_stage.map, 0, (size_t)atlas_bytes);
    if (!vk_ui_fill_image(g, g->atlas.img, &g->atlas_stage, UI_ATLAS_DIM,
                    UI_ATLAS_DIM, UI_ATLAS_DIM))
        return false;
    vk_ui_write_image_desc(g, g->frame_set, 6, g->atlas.view, g->nearest);
    g->glyphs = calloc(VK_UI_GLYPHS, sizeof(GlyphInst));
    g->clips = calloc(VK_UI_CLIPS, sizeof(ClipRect));
    return g->glyphs && g->clips;
}

// The colour emoji's atlas: sRGB-encoded premultiplied BGRA that
// color_glyph_fs decodes itself. Starts as zeros; upload_color_atlas fills
// it. Where it can't be made, colour glyphs aren't drawn.
void vk_ui_make_color_atlas(UiGpu *g) {
    const uint32_t dim = UI_COLOR_ATLAS_DIM;
    VkDeviceSize bytes = (VkDeviceSize)dim * dim * 4u;
    VkImageUsageFlags use = VK_IMAGE_USAGE_SAMPLED_BIT |
                            VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    VkUiImage im = { 0 };
    bool ok = vk_ui_make_buffer(g, &g->color_stage,
                                VK_BUFFER_USAGE_TRANSFER_SRC_BIT, bytes);
    if (ok) {
        memset(g->color_stage.map, 0, (size_t)bytes);
        ok = vk_ui_make_image(
                 g, &im, VK_FORMAT_B8G8R8A8_UNORM, dim, dim, use) &&
             vk_ui_fill_image(g, im.img, &g->color_stage, dim, dim, dim);
    }
    if (ok) im.set = vk_ui_alloc_set(g, g->image_pool, g->image_dsl);
    if (!im.set) {
        vk_ui_drop_image(g, &im);
        vk_ui_drop_buffer(g, &g->color_stage);
        g->color_atlas_failed = true;
        return;
    }
    vk_ui_write_image_desc(g, im.set, 0, im.view, g->nearest);
    g->color_atlas = im;
}

// Doubles an instance buffer until `need` fit, as far as the device allows.
// The frame's buffers are free: vk_ui_wait_frame ran before this.
static void reserve(UiGpu *g, VkUiInstances *in, uint64_t need) {
    if (need <= in->cap) return;
    uint64_t limit = g->max_storage / in->stride;
    if (limit > UINT32_MAX) limit = UINT32_MAX;
    uint64_t next = in->cap;
    while (next < need && next < limit) next *= 2u;
    if (next > limit) next = limit;
    if (next <= in->cap) return;
    void *cpu = calloc((size_t)next, in->stride);
    VkUiBuffer grown;
    if (!cpu) return;
    if (!vk_ui_make_buffer(g, &grown, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                           next * in->stride)) {
        free(cpu);
        return;
    }
    vk_ui_drop_buffer(g, &in->gpu);
    free(in->cpu);
    in->gpu = grown;
    in->cpu = cpu;
    in->cap = (uint32_t)next;
    write_buffer_desc(g, in->binding, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                      &in->gpu);
}

// Makes room for a frame's instances. What still does not fit is not
// drawn, and the first such frame says so.
void vk_ui_reserve_frame(
    UiGpu *g, uint64_t quads, uint64_t tris, uint64_t strokes,
    uint64_t images) {
    reserve(g, &g->quads, quads);
    reserve(g, &g->tris, tris);
    reserve(g, &g->strokes, strokes);
    reserve(g, &g->imgs, images);
    bool short_of = quads > g->quads.cap || tris > g->tris.cap ||
                    strokes > g->strokes.cap || images > g->imgs.cap;
    if (short_of && !g->short_reported) {
        g->short_reported = true;
        fprintf(stderr,
                "ui vulkan: a frame is too large to draw whole: room for "
                "%u of %llu quads, %u of %llu triangles, %u of %llu "
                "strokes, %u of %llu images\n",
                g->quads.cap, (unsigned long long)quads, g->tris.cap,
                (unsigned long long)tris, g->strokes.cap,
                (unsigned long long)strokes, g->imgs.cap,
                (unsigned long long)images);
    }
}
#endif
