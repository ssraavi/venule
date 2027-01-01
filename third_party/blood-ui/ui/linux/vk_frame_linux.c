// Venule's Vulkan renderer for Blood's ui on Linux: one frame, in the
// banded layer order wgpu_linux.c drew (base then overlay; within each
// ascending draw band: quads, tris, images, strokes, glyphs), and the
// headless read back. See vk_linux.h.
#define _POSIX_C_SOURCE 200809L
#include "vk_linux.h"

#if UI_LINUX_HAS_VULKAN
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000uLL + (uint64_t)ts.tv_nsec;
}

// Where a frame records and which instances it draws.
typedef struct {
    UiGpu *g;
    VkCommandBuffer cmd;
    const StrokeInst *strokes;
    VkPipeline bound;
} Pass;

// One layer's instances, as ranges of the frame's buffers.
typedef struct {
    uint32_t q_start, q_count;
    uint32_t t_start, t_count;
    uint32_t i_start, i_count;
    uint32_t s_start, s_count;
    uint32_t ig_start, ig_count;
    uint32_t g_start, g_count;
    uint32_t max_band;
    uint32_t mask[UI_BAND_MASK_WORDS];
    uint32_t ig_mask[UI_BAND_MASK_WORDS];
    uint32_t g_mask[UI_BAND_MASK_WORDS];
    uint32_t ig_first[UI_MAX_DRAW_BAND + 1u];
    uint32_t ig_by_band[UI_MAX_DRAW_BAND + 1u];
    uint32_t g_first[UI_MAX_DRAW_BAND + 1u];
    uint32_t g_by_band[UI_MAX_DRAW_BAND + 1u];
} Layer;

static void bind(Pass *p, uint32_t pso) {
    VkPipeline want = p->g->pso[pso];
    if (p->bound == want) return;
    vk_ui_vkCmdBindPipeline(p->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, want);
    p->bound = want;
}

static void draw(
    Pass *p, uint32_t pso, uint32_t verts, uint32_t first, uint32_t count) {
    if (count == 0) return;
    bind(p, pso);
    vk_ui_vkCmdDraw(p->cmd, verts, count, 0, first);
}

// Runs of regular quads and vibrancy hole punches (kind 1), in order.
static void draw_quads(Pass *p, uint32_t first, uint32_t count) {
    const QuadInst *q = p->g->quads.cpu;
    uint32_t i = first, end = first + count;
    while (i < end) {
        bool vib = q[i].kind == 1u;
        uint32_t j = i + 1;
        while (j < end && (q[j].kind == 1u) == vib) j++;
        draw(p, vib ? VK_UI_PSO_VIBRANCY : VK_UI_PSO_QUAD, 6, i, j - i);
        i = j;
    }
}

// One draw per run of instances naming the same image; an instance whose
// image is not uploaded draws nothing.
static void draw_images(Pass *p, uint32_t first, uint32_t count) {
    UiGpu *g = p->g;
    const ImageInst *im = g->imgs.cpu;
    uint32_t i = first, end = first + count;
    while (i < end) {
        uint32_t id = im[i].image;
        uint32_t j = i + 1;
        while (j < end && im[j].image == id) j++;
        uint32_t slot = vk_ui_image_index(id);
        if (slot != UINT32_MAX && g->images[slot].set) {
            bind(p, VK_UI_PSO_IMAGE);
            vk_ui_vkCmdBindDescriptorSets(
                p->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g->image_pl, 1, 1,
                &g->images[slot].set, 0, NULL);
            vk_ui_vkCmdDraw(p->cmd, 6, j - i, 0, i);
        }
        i = j;
    }
}

// A colour glyph's alpha is negative: text_linux.c marks it so.
static bool glyph_is_color(const GlyphInst *gi) {
    uint16_t c[4];
    memcpy(c, &gi->color, sizeof(c));
    return (c[3] & 0x8000u) != 0u && (c[3] & 0x7FFFu) != 0u;
}

// Runs of plain glyphs and colour emoji, in order.
static void draw_glyphs(Pass *p, uint32_t first, uint32_t count) {
    UiGpu *g = p->g;
    if (!g->color_atlas.set && !g->color_atlas_failed) {
        draw(p, VK_UI_PSO_GLYPH, 6, first, count);
        return;
    }
    uint32_t i = first, end = first + count;
    while (i < end) {
        bool color = glyph_is_color(&g->glyphs[i]);
        uint32_t j = i + 1;
        while (j < end && glyph_is_color(&g->glyphs[j]) == color) j++;
        if (!color) {
            draw(p, VK_UI_PSO_GLYPH, 6, i, j - i);
        } else if (g->color_atlas.set) {
            bind(p, VK_UI_PSO_COLOR_GLYPH);
            vk_ui_vkCmdBindDescriptorSets(
                p->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g->image_pl, 1, 1,
                &g->color_atlas.set, 0, NULL);
            vk_ui_vkCmdDraw(p->cmd, 6, j - i, 0, i);
        }
        i = j;
    }
}

static void draw_unbanded(Pass *p, const Layer *l) {
    draw_quads(p, l->q_start, l->q_count);
    draw(p, VK_UI_PSO_TRI, 3, l->t_start, l->t_count);
    draw_images(p, l->i_start, l->i_count);
    draw(p, VK_UI_PSO_STROKE, 6, l->s_start, l->s_count);
    draw_glyphs(p, l->ig_start, l->ig_count);
    draw_glyphs(p, l->g_start, l->g_count);
}

static void draw_layer(Pass *p, const Layer *l, bool icons) {
    if (l->max_band == 0u) {
        draw_unbanded(p, l);
        return;
    }
    UiGpu *g = p->g;
    uint32_t qi = l->q_start, qe = l->q_start + l->q_count;
    uint32_t ti = l->t_start, te = l->t_start + l->t_count;
    uint32_t ii = l->i_start, ie = l->i_start + l->i_count;
    uint32_t si = l->s_start, se = l->s_start + l->s_count;
    for (uint32_t b = ui_band_mask_next(l->mask, 0u); b <= UI_MAX_DRAW_BAND;
         b = ui_band_mask_next(l->mask, b + 1u)) {
        if (qi < qe) {
            uint32_t end = ui_quad_band_end(g->quads.cpu, qi, qe, b);
            draw_quads(p, qi, end - qi);
            qi = end;
        }
        if (ti < te) {
            uint32_t end = ui_tri_band_end(g->tris.cpu, ti, te, b);
            draw(p, VK_UI_PSO_TRI, 3, ti, end - ti);
            ti = end;
        }
        if (ii < ie) {
            uint32_t end = ui_image_band_end(g->imgs.cpu, ii, ie, b);
            draw_images(p, ii, end - ii);
            ii = end;
        }
        if (si < se) {
            uint32_t end = ui_stroke_band_end(p->strokes, si, se, b);
            draw(p, VK_UI_PSO_STROKE, 6, si, end - si);
            si = end;
        }
        if (icons && ui_band_mask_has(l->ig_mask, b)) {
            draw_glyphs(p, l->ig_first[b], l->ig_by_band[b]);
        }
        if (ui_band_mask_has(l->g_mask, b)) {
            draw_glyphs(p, l->g_first[b], l->g_by_band[b]);
        }
    }
}

// Whether strokes[0..sn) can upload as they are: base before overlay, every
// clip slot valid, no overlay stroke cut off past cap, and non-decreasing
// draw bands within each layer.
static bool strokes_direct_banded(
    const StrokeInst *strokes, uint32_t sn, uint64_t stroke_count,
    uint32_t cap, uint32_t fb_cn, Layer *base, Layer *ov,
    uint32_t *base_n) {
    bool seen_ov = false;
    uint32_t n = 0u, prev_b = 0u, base_max = 0u, ov_max = 0u;
    uint32_t bm[UI_BAND_MASK_WORDS] = { 0 };
    uint32_t om[UI_BAND_MASK_WORDS] = { 0 };
    for (uint32_t i = 0u; i < sn; i++) {
        if (!clip_ok(strokes[i].meta[0], fb_cn)) return false;
        uint32_t b = ui_stroke_band(&strokes[i]);
        bool is_ov = (strokes[i].meta[2] & UI_STROKE_OVERLAY) != 0u;
        if (is_ov && !seen_ov) {
            seen_ov = true;
            prev_b = 0u;
        }
        if ((!is_ov && seen_ov) || b < prev_b) return false;
        prev_b = b;
        if (is_ov) {
            if (b > ov_max) ov_max = b;
            ui_band_mask_set(om, b);
        } else {
            if (b > base_max) base_max = b;
            ui_band_mask_set(bm, b);
            n++;
        }
    }
    if (seen_ov && stroke_count > cap) return false;
    ui_band_mask_or(base->mask, bm);
    ui_band_mask_or(ov->mask, om);
    if (base_max > base->max_band) base->max_band = base_max;
    if (ov_max > ov->max_band) ov->max_band = ov_max;
    *base_n = n;
    return true;
}

static void merge_layer(
    Layer *l, uint32_t max_band, const uint32_t mask[UI_BAND_MASK_WORDS]) {
    ui_band_mask_or(l->mask, mask);
    if (max_band > l->max_band) l->max_band = max_band;
}

// Glyphs of one layer from `start`, by draw band when the layer has bands.
static uint32_t shape_layer(
    UiGpu *g, const TextRun *runs, uint32_t rn, const uint8_t *text,
    uint64_t text_len, bool overlay, uint32_t start, uint32_t *cn,
    uint32_t fb_cn, uint32_t max_band, const uint32_t *mask,
    uint32_t *first, uint32_t *count) {
    if (max_band == 0u) {
        return ui_text_shape(g->text, runs, rn, text, text_len, overlay,
                             g->glyphs, start, VK_UI_GLYPHS, g->clips, cn,
                             VK_UI_CLIPS, fb_cn);
    }
    memset(first, 0, (UI_MAX_DRAW_BAND + 1u) * sizeof(uint32_t));
    memset(count, 0, (UI_MAX_DRAW_BAND + 1u) * sizeof(uint32_t));
    uint32_t total = 0u;
    for (uint32_t b = ui_band_mask_next(mask, 0u); b <= UI_MAX_DRAW_BAND;
         b = ui_band_mask_next(mask, b + 1u)) {
        uint32_t pos = start + total;
        first[b] = pos;
        if (pos >= VK_UI_GLYPHS) break;
        uint32_t wrote = ui_text_shape_band(
            g->text, runs, rn, text, text_len, overlay, g->glyphs, pos,
            VK_UI_GLYPHS, g->clips, cn, VK_UI_CLIPS, fb_cn, (int32_t)b);
        if (wrote > VK_UI_GLYPHS - pos) wrote = VK_UI_GLYPHS - pos;
        count[b] = wrote;
        total += wrote;
    }
    return total;
}

// The points the target covers: exact where the shell asked for pixels, so
// drawing and the pointer share one scale.
static float viewport_pt(
    uint32_t pt, float scale, uint32_t asked_px, uint32_t px) {
    if (asked_px > 0u && scale > 0.0f && px > 0u) return (float)px / scale;
    return (float)pt;
}

// The frame's quads (behind a sidebar backing, band 0, where the Mac shows
// its vibrancy view), images, strokes and triangles, split into layers.
static void partition(
    UiGpu *g, const TriInst *tris, uint32_t tri_count,
    const QuadInst *quads, uint32_t quad_count, const StrokeInst *strokes,
    uint32_t stroke_count, const ImageInst *images, uint32_t image_count,
    uint32_t fb_cn, float sidebar_w_pt, Layer *base, Layer *ov,
    const StrokeInst **s_src) {
    uint32_t pb[UI_BAND_MASK_WORDS], po[UI_BAND_MASK_WORDS];
    uint32_t bn = 0u, on = 0u, bmax = 0u, omax = 0u, qn = 0u;
    QuadInst *qd = g->quads.cpu;
    if (isfinite(sidebar_w_pt) && sidebar_w_pt > 0.0f) {
        float c = vk_ui_srgb_to_lin(24), d = vk_ui_srgb_to_lin(26);
        memset(&qd[0], 0, sizeof(qd[0]));
        qd[0].rect = (blood_f32x4){ 0.0f, 0.0f, sidebar_w_pt,
                                    viewport_pt(g->height_pt, g->scale,
                                                g->target_px_h, g->px_h) };
        qd[0].fill = (blood_f16x4){ (_Float16)c, (_Float16)c, (_Float16)d,
                                    (_Float16)1.0f };
        qn = 1u;
        ui_band_mask_set(base->mask, 0u);
    }
    uint32_t q_cap = g->quads.cap > qn ? g->quads.cap - qn : 0u;
    ui_partition_quads_banded(quads, quad_count, fb_cn, qd + qn, q_cap, &bn,
                              &bmax, pb, &on, &omax, po);
    base->q_count = qn + bn;
    ov->q_start = base->q_count;
    ov->q_count = on;
    merge_layer(base, bmax, pb);
    merge_layer(ov, omax, po);

    ui_partition_images_banded(images, image_count, fb_cn, g->imgs.cpu,
                               g->imgs.cap, &bn, &bmax, pb, &on, &omax, po);
    base->i_count = bn;
    ov->i_start = bn;
    ov->i_count = on;
    merge_layer(base, bmax, pb);
    merge_layer(ov, omax, po);

    // paint_live already emits base strokes before overlay strokes, so
    // when bands are also in order they upload as they are.
    uint32_t sn = strokes ? (stroke_count < g->strokes.cap
                                 ? stroke_count : g->strokes.cap) : 0u;
    *s_src = strokes;
    bn = on = 0u;
    if (sn > 0u && strokes_direct_banded(strokes, sn, stroke_count,
                                         g->strokes.cap, fb_cn, base, ov,
                                         &bn)) {
        on = sn - bn;
    } else if (sn > 0u) {
        // Otherwise they are split into the strokes' CPU copy.
        *s_src = g->strokes.cpu;
        ui_partition_strokes_banded(
            strokes, stroke_count, fb_cn, g->strokes.cpu, g->strokes.cap,
            &bn, &bmax, pb, &on, &omax, po);
        merge_layer(base, bmax, pb);
        merge_layer(ov, omax, po);
    }
    base->s_count = bn;
    ov->s_start = bn;
    ov->s_count = on;

    bn = on = 0u;
    if (tris && tri_count > 0u) {
        ui_partition_tris_banded(tris, tri_count, fb_cn, g->tris.cpu,
                                 g->tris.cap, &bn, &bmax, pb, &on, &omax,
                                 po);
        merge_layer(base, bmax, pb);
        merge_layer(ov, omax, po);
    }
    base->t_count = bn;
    ov->t_start = bn;
    ov->t_count = on;
}

// Marks each layer's text bands; icon runs are the first ic_prefix runs.
static void mark_text_bands(
    const TextRun *runs, uint32_t run_count, uint32_t ic_prefix,
    Layer *base, Layer *ov) {
    for (uint32_t i = 0u; i < run_count; i++) {
        uint32_t b = ui_run_band(&runs[i]);
        Layer *l = (runs[i].align & UI_RUN_OVERLAY) != 0u ? ov : base;
        ui_band_mask_set(i < ic_prefix ? l->ig_mask : l->g_mask, b);
        if (b > l->max_band) l->max_band = b;
    }
    ui_band_mask_or(base->mask, base->ig_mask);
    ui_band_mask_or(base->mask, base->g_mask);
    ui_band_mask_or(ov->mask, ov->ig_mask);
    ui_band_mask_or(ov->mask, ov->g_mask);
}

// Shapes caller runs before icon runs so caller text keeps glyph priority;
// draw_layer draws the icon glyphs first in each band. When earlier
// frames' glyphs leave no room, the atlas starts over and the frame is
// shaped again; a frame too big for an empty atlas draws what fits.
static uint32_t shape_frame(
    UiGpu *g, const TextRun *runs, uint32_t run_count, uint32_t ic_prefix,
    const uint8_t *text, uint64_t text_len, uint32_t fb_cn, Layer *base,
    Layer *ov, uint32_t *cn) {
    bool fresh = ui_text_begin_frame(g->text);
    const TextRun *caller = runs ? runs + ic_prefix : NULL;
    uint32_t crn = run_count - ic_prefix;
    do {
        *cn = fb_cn;
        uint32_t bg = shape_layer(g, caller, crn, text, text_len, false, 0u,
                                  cn, fb_cn, base->max_band, base->g_mask,
                                  base->g_first, base->g_by_band);
        uint32_t og = shape_layer(g, caller, crn, text, text_len, true, bg,
                                  cn, fb_cn, ov->max_band, ov->g_mask,
                                  ov->g_first, ov->g_by_band);
        uint32_t bi = 0u, oi = 0u;
        if (ic_prefix > 0u && runs) {
            bi = shape_layer(g, runs, ic_prefix, text, text_len, false,
                             bg + og, cn, fb_cn, base->max_band,
                             base->ig_mask, base->ig_first,
                             base->ig_by_band);
            oi = shape_layer(g, runs, ic_prefix, text, text_len, true,
                             bg + og + bi, cn, fb_cn, ov->max_band,
                             ov->ig_mask, ov->ig_first, ov->ig_by_band);
        }
        base->g_start = 0u;
        base->g_count = bg;
        ov->g_start = bg;
        ov->g_count = og;
        base->ig_start = bg + og;
        base->ig_count = bi;
        ov->ig_start = bg + og + bi;
        ov->ig_count = oi;
    } while (!fresh && (fresh = ui_text_begin_frame(g->text)));
    return ov->ig_start + ov->ig_count;
}

// Copies rows [y0, y1) of a square atlas through its staging buffer.
static void copy_rows(
    VkCommandBuffer cmd, VkImage img, const VkUiBuffer *stage,
    const uint8_t *px, uint32_t dim, uint32_t texel, uint32_t y0,
    uint32_t y1) {
    size_t row = (size_t)dim * texel, off = (size_t)y0 * row;
    memcpy((uint8_t *)stage->map + off, px + off, (size_t)(y1 - y0) * row);
    vk_ui_image_barrier(
        cmd, img, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT,
        VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy copy = {
        .bufferOffset = off,
        .bufferRowLength = dim,
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .imageOffset = { 0, (int32_t)y0, 0 },
        .imageExtent = { dim, y1 - y0, 1 },
    };
    vk_ui_vkCmdCopyBufferToImage(
        cmd, stage->buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
        &copy);
    vk_ui_image_barrier(
        cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

// Copies the atlas rows text_linux.c wrote since the last frame.
static void upload_atlases(UiGpu *g, VkCommandBuffer cmd) {
    uint32_t y0 = 0, y1 = 0;
    if (ui_text_take_dirty(g->text, &y0, &y1)) {
        copy_rows(cmd, g->atlas.img, &g->atlas_stage, ui_text_atlas(g->text),
                  UI_ATLAS_DIM, 1u, y0, y1);
    }
    const uint8_t *color = ui_text_color_atlas(g->text);
    if (color && g->color_atlas.set &&
        ui_text_take_color_dirty(g->text, &y0, &y1)) {
        copy_rows(cmd, g->color_atlas.img, &g->color_stage, color,
                  UI_COLOR_ATLAS_DIM, 4u, y0, y1);
    }
}

// Writes the frame's uniforms, glyphs, clips and instances where the
// shaders read them. The last frame has finished with them.
static void upload_frame(
    UiGpu *g, const Layer *ov, uint32_t gn, uint32_t cn,
    const StrokeInst *s_src) {
    float target_px[2] = { (float)g->px_w, (float)g->px_h };
    memcpy(g->target_px.map, target_px, sizeof(target_px));
    FrameUniforms u = {
        .viewport_pt = {
            viewport_pt(g->width_pt, g->scale, g->target_px_w, g->px_w),
            viewport_pt(g->height_pt, g->scale, g->target_px_h, g->px_h),
        },
        .scale = g->scale,
        .frame_ix = g->frame_ix++,
    };
    memcpy(g->uni.map, &u, sizeof(u));
    memcpy(g->glyph_buf.map, g->glyphs, (size_t)gn * sizeof(GlyphInst));
    uint32_t upload_cn = cn;
    if (cn < g->prev_clip_count) {
        memset(g->clips + cn, 0,
               (size_t)(g->prev_clip_count - cn) * sizeof(ClipRect));
        upload_cn = g->prev_clip_count;
    }
    memcpy(g->clip_buf.map, g->clips, (size_t)upload_cn * sizeof(ClipRect));
    g->prev_clip_count = cn;
    uint32_t qn = ov->q_start + ov->q_count;
    uint32_t tn = ov->t_start + ov->t_count;
    uint32_t sn = ov->s_start + ov->s_count;
    uint32_t in = ov->i_start + ov->i_count;
    memcpy(g->quads.gpu.map, g->quads.cpu, (size_t)qn * sizeof(QuadInst));
    memcpy(g->tris.gpu.map, g->tris.cpu, (size_t)tn * sizeof(TriInst));
    if (sn) {
        memcpy(g->strokes.gpu.map, s_src, (size_t)sn * sizeof(StrokeInst));
    }
    memcpy(g->imgs.gpu.map, g->imgs.cpu, (size_t)in * sizeof(ImageInst));
}

// The image this frame draws into, or VK_NULL_HANDLE; makes the swapchain
// again once when it is out of date.
static VkFramebuffer acquire(UiGpu *g, uint32_t *ix, VkImage *img) {
    if (g->headless) {
        *img = g->target.img;
        return g->target_fb;
    }
    for (int attempt = 0; attempt < 2; attempt++) {
        VkResult r = vk_ui_vkAcquireNextImageKHR(
            g->device, g->swapchain, UINT64_MAX, g->acquired,
            VK_NULL_HANDLE, ix);
        if (r == VK_SUBOPTIMAL_KHR) g->surface_ok = false;
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) {
            *img = g->swap_img[*ix];
            return g->swap_fb[*ix];
        }
        vk_ui_check(g, r);
        if (r != VK_ERROR_OUT_OF_DATE_KHR) return VK_NULL_HANDLE;
        g->surface_ok = false;
        if (attempt == 0 && !vk_ui_configure(g)) return VK_NULL_HANDLE;
    }
    return VK_NULL_HANDLE;
}

static VkClearValue clear_colour(const UiGpu *g) {
    VkClearValue c = { .color = { .float32 = { 0.0f, 0.0f, 0.0f, 0.0f } } };
    if (g->transparent || g->post_next) return c;
    uint8_t r = g->theme_light ? 236 : 22, b = g->theme_light ? 236 : 24;
    c.color.float32[0] = vk_ui_srgb_to_lin(r);
    c.color.float32[1] = vk_ui_srgb_to_lin(r);
    c.color.float32[2] = vk_ui_srgb_to_lin(b);
    c.color.float32[3] = 1.0f;
    return c;
}

static bool record(
    UiGpu *g, VkFramebuffer fb, VkImage img, const Layer *base,
    const Layer *ov, const StrokeInst *s_src, bool icons) {
    VkCommandBufferBeginInfo bi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (!vk_ui_check(g, vk_ui_vkBeginCommandBuffer(g->cmd, &bi)))
        return false;
    upload_atlases(g, g->cmd);
    VkClearValue clear = clear_colour(g);
    VkRenderPassBeginInfo rp = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
        .renderPass = g->pass,
        .framebuffer = fb,
        .renderArea = { { 0, 0 }, { g->px_w, g->px_h } },
        .clearValueCount = 1,
        .pClearValues = &clear,
    };
    vk_ui_vkCmdBeginRenderPass(g->cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    // Y points down, as in wgpu: the viewport starts at the bottom row.
    VkViewport vp = {
        0.0f, (float)g->px_h, (float)g->px_w, -(float)g->px_h, 0.0f, 1.0f
    };
    VkRect2D sc = { { 0, 0 }, { g->px_w, g->px_h } };
    vk_ui_vkCmdSetViewport(g->cmd, 0, 1, &vp);
    vk_ui_vkCmdSetScissor(g->cmd, 0, 1, &sc);
    vk_ui_vkCmdBindDescriptorSets(
        g->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g->frame_pl, 0, 1,
        &g->frame_set, 0, NULL);
    Pass p = { g, g->cmd, s_src, VK_NULL_HANDLE };
    draw_layer(&p, base, icons);
    draw_layer(&p, ov, icons);
    vk_ui_vkCmdEndRenderPass(g->cmd);
    if (g->post_next) {
        UiLinuxPostPass fn = g->post_next;
        void *ctx = g->post_ctx;
        g->post_next = NULL;
        g->post_ctx = NULL;
        // Vulkan handles: the device, the command buffer and the target,
        // left in TRANSFER_SRC_OPTIMAL.
        fn(ctx, g->device, g->cmd, img, g->px_w, g->px_h);
    }
    return vk_ui_check(g, vk_ui_vkEndCommandBuffer(g->cmd));
}

static bool submit(UiGpu *g, uint32_t ix) {
    VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo si = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = g->headless ? 0u : 1u,
        .pWaitSemaphores = &g->acquired,
        .pWaitDstStageMask = &stage,
        .commandBufferCount = 1,
        .pCommandBuffers = &g->cmd,
        .signalSemaphoreCount = g->headless ? 0u : 1u,
        .pSignalSemaphores = g->headless ? NULL : &g->rendered[ix],
    };
    if (!vk_ui_check(g, vk_ui_vkResetFences(g->device, 1, &g->frame_fence)))
        return false;
    if (!vk_ui_check(g, vk_ui_vkQueueSubmit(
                            g->queue, 1, &si, g->frame_fence)))
        return false;
    g->frame_pending = true;
    return true;
}

static bool present(UiGpu *g, uint32_t ix) {
    if (g->headless) {
        // Headless frames are read back: finish this one now.
        vk_ui_wait_frame(g);
        return !g->lost;
    }
    VkPresentInfoKHR pi = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &g->rendered[ix],
        .swapchainCount = 1,
        .pSwapchains = &g->swapchain,
        .pImageIndices = &ix,
    };
    VkResult r = vk_ui_vkQueuePresentKHR(g->queue, &pi);
    if (r == VK_SUBOPTIMAL_KHR || r == VK_ERROR_OUT_OF_DATE_KHR) {
        g->surface_ok = false;
    }
    return r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR || vk_ui_check(g, r);
}

uint64_t ui_gpu_render_scene(
    UiGpu *g, const TriInst *tris, uint32_t tri_count,
    const QuadInst *quads, uint32_t quad_count, const TextRun *runs,
    uint32_t run_count, const uint8_t *text_bytes, uint64_t text_len,
    const StrokeInst *strokes, uint32_t stroke_count,
    const ImageInst *images, uint32_t image_count, const ClipRect *clips,
    uint32_t clip_count, float sidebar_w_pt) {
    if (!g) return 0;
    uint32_t ic_prefix = g->icon_run_prefix;
    g->icon_run_prefix = 0u;
    if (ic_prefix > run_count) ic_prefix = run_count;
    vk_ui_wait_frame(g);
    if (!g->device || g->lost || !vk_ui_configure(g)) return 0;
    bool sidebar = isfinite(sidebar_w_pt) && sidebar_w_pt > 0.0f;
    uint32_t img_need = images ? image_count : 0u;
    vk_ui_reserve_frame(
        g, (quads ? (uint64_t)quad_count : 0u) + sidebar,
        tris ? tri_count : 0u, strokes ? stroke_count : 0u, img_need);
    Layer layers[2];
    Layer *base = &layers[0], *ov = &layers[1];
    memset(layers, 0, sizeof(layers));
    // The frame's own clips take slots 0..fb_cn; the clips text shaping
    // appends follow them.
    uint32_t fb_cn = clips ? (clip_count < VK_UI_CLIPS ? clip_count
                                                       : VK_UI_CLIPS) : 0u;
    if (fb_cn > 0u) memcpy(g->clips, clips, (size_t)fb_cn * sizeof(ClipRect));
    const StrokeInst *s_src = NULL;
    partition(g, tris, tri_count, quads, quad_count, strokes, stroke_count,
              images, img_need, fb_cn, sidebar_w_pt, base, ov, &s_src);
    bool has_text = runs && run_count > 0u && text_bytes;
    if (has_text) mark_text_bands(runs, run_count, ic_prefix, base, ov);
    uint32_t cn = fb_cn;
    uint32_t gn = shape_frame(g, has_text ? runs : NULL,
                              has_text ? run_count : 0u,
                              has_text ? ic_prefix : 0u, text_bytes,
                              text_len, fb_cn, base, ov, &cn);
    if (ui_text_color_atlas(g->text) && !g->color_atlas.set &&
        !g->color_atlas_failed) {
        vk_ui_make_color_atlas(g);
    }
    uint64_t t0 = now_ns();
    uint32_t ix = 0;
    VkImage img = VK_NULL_HANDLE;
    VkFramebuffer fb = acquire(g, &ix, &img);
    if (!fb) return 0;
    upload_frame(g, ov, gn, cn, s_src);
    bool presented = record(g, fb, img, base, ov, s_src, ic_prefix > 0u) &&
                     submit(g, ix) && present(g, ix);
    uint64_t us = (now_ns() - t0) / 1000uLL;
    return presented ? (us > 0uLL ? us : 1uLL) : 0uLL;
}

// Copies the headless target into the read back buffer as tight BGRA.
static bool read_target(UiGpu *g) {
    VkDeviceSize bytes = (VkDeviceSize)g->px_w * g->px_h * 4u;
    if (g->readback.size < bytes) {
        vk_ui_drop_buffer(g, &g->readback);
        if (!vk_ui_make_buffer(g, &g->readback,
                               VK_BUFFER_USAGE_TRANSFER_DST_BIT, bytes))
            return false;
    }
    vk_ui_wait_frame(g);
    VkCommandBufferBeginInfo bi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (g->lost || !vk_ui_check(g, vk_ui_vkBeginCommandBuffer(g->cmd, &bi)))
        return false;
    VkBufferImageCopy copy = {
        .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
        .imageExtent = { g->px_w, g->px_h, 1 },
    };
    vk_ui_vkCmdCopyImageToBuffer(
        g->cmd, g->target.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        g->readback.buf, 1, &copy);
    if (!vk_ui_check(g, vk_ui_vkEndCommandBuffer(g->cmd)) ||
        !submit(g, 0))
        return false;
    vk_ui_wait_frame(g);
    return !g->lost;
}

uint64_t ui_gpu_read_pixels(UiGpu *g, uint8_t *dst, uint64_t dst_cap) {
    if (!g || !g->device || g->lost || !g->headless || !g->target.img ||
        g->px_w == 0 || g->px_h == 0)
        return 0uLL;
    if (dst_cap == 0uLL) return ((uint64_t)g->px_w << 32) | g->px_h;
    uint64_t total = (uint64_t)g->px_w * g->px_h * 4u;
    if (!dst || dst_cap < total || total > (uint64_t)SIZE_MAX) return 0uLL;
    if (!read_target(g)) return 0uLL;
    memcpy(dst, g->readback.map, (size_t)total);
    return total;
}

// Tight BGRA, linear premultiplied and sRGB encoded, to straight-alpha sRGB
// RGBA, so translucent pixels are neither darkened nor blown out.
static void unpremultiply(uint8_t *px, size_t total) {
    for (size_t i = 0; i < total; i += 4u) {
        uint8_t bl = px[i], gr = px[i + 1u], r = px[i + 2u];
        uint8_t al = px[i + 3u];
        if (al == 0u) {
            memset(px + i, 0, 4u);
        } else if (al == 255u) {
            px[i] = r;
            px[i + 2u] = bl;
        } else {
            float af = (float)al / 255.0f;
            px[i] = vk_ui_lin_to_srgb_u8(vk_ui_srgb_to_lin(r) / af);
            px[i + 1u] = vk_ui_lin_to_srgb_u8(vk_ui_srgb_to_lin(gr) / af);
            px[i + 2u] = vk_ui_lin_to_srgb_u8(vk_ui_srgb_to_lin(bl) / af);
        }
    }
}

bool ui_gpu_save_png(UiGpu *g, const char *path) {
    if (!g || !path) return false;
    uint64_t total = (uint64_t)g->px_w * g->px_h * 4u;
    uint8_t *px = total && total <= SIZE_MAX ? malloc((size_t)total) : NULL;
    if (!px) return false;
    bool ok = ui_gpu_read_pixels(g, px, total) == total;
    if (ok) unpremultiply(px, (size_t)total);
    ok = ok && ui_linux_write_png(path, px, g->px_w, g->px_h);
    free(px);
    return ok;
}
#endif
