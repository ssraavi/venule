// Text measurement for Blood's ui on Linux, and the renderer stubs a build
// without Vulkan headers gets: what wgpu_linux.c held besides the wgpu
// renderer, which vk_linux.c replaces. Otherwise unchanged.
#define _POSIX_C_SOURCE 200809L
#include "ui_linux.h"
#include "../ui_ime.h"

// Direct single-pass HarfBuzz/FreeType/Fontconfig measurement whenever those headers are in the
// include path (every real desktop Linux build), unless -DUI_LINUX_MEASURE_DIRECT_HB=0 is set.
// When -DUI_LINUX_HAS_TEXT=1 is forced without those headers (e.g. headerless ui_text_shape mock
// unit tests), or when -DUI_LINUX_MEASURE_DIRECT_HB=0 is defined, the fallback path below is used.
#if !defined(UI_LINUX_MEASURE_DIRECT_HB) && UI_LINUX_HAS_TEXT && defined(__has_include)
#  if __has_include(<fontconfig/fontconfig.h>) && __has_include(<ft2build.h>) && \
      __has_include(<hb.h>) && __has_include(<hb-ft.h>)
#    define UI_LINUX_MEASURE_DIRECT_HB 1
#  endif
#endif
#ifndef UI_LINUX_MEASURE_DIRECT_HB
#  define UI_LINUX_MEASURE_DIRECT_HB 0
#endif


#if !UI_LINUX_HAS_VULKAN
#include <errno.h>

UiGpu *ui_gpu_create(const UiSurface *surf, uint32_t width_pt, uint32_t height_pt, float scale) {
    (void)surf; (void)width_pt; (void)height_pt; (void)scale;
    errno = ENOSYS;
    return NULL;
}

uint32_t ui_gpu_max_dim(const UiGpu *g) {
    (void)g;
    return UI_MAX_IMAGE_DIM;
}

void ui_gpu_enable_transparency(UiGpu *g) { (void)g; }

void ui_gpu_set_theme(UiGpu *g, bool light) { (void)g; (void)light; }

void ui_gpu_resize_px(
    UiGpu *g, uint32_t width_pt, uint32_t height_pt, uint32_t px_w, uint32_t px_h, float scale
) {
    (void)g; (void)width_pt; (void)height_pt; (void)px_w; (void)px_h; (void)scale;
}

void ui_gpu_resize(UiGpu *g, uint32_t width_pt, uint32_t height_pt, float scale) {
    (void)g; (void)width_pt; (void)height_pt; (void)scale;
}

void ui_gpu_retire_swapchain(UiGpu *g) { (void)g; }

uint64_t ui_gpu_render_scene(
    UiGpu *g,
    const TriInst *tris, uint32_t tri_count,
    const QuadInst *quads, uint32_t quad_count,
    const TextRun *runs, uint32_t run_count,
    const uint8_t *text_bytes, uint64_t text_len,
    const StrokeInst *strokes, uint32_t stroke_count,
    const ImageInst *images, uint32_t image_count,
    const ClipRect *clips, uint32_t clip_count,
    float sidebar_w_pt
) {
    (void)g; (void)quads; (void)quad_count; (void)runs; (void)run_count;
    (void)tris; (void)tri_count;
    (void)text_bytes; (void)text_len; (void)strokes; (void)stroke_count;
    (void)images; (void)image_count; (void)clips; (void)clip_count; (void)sidebar_w_pt;
    errno = ENOSYS;
    return 0;
}

bool ui_gpu_register_face(UiGpu *g, uint32_t face, const uint8_t *spec, uint64_t spec_len, uint32_t weight) {
    (void)g; (void)face; (void)spec; (void)spec_len; (void)weight;
    errno = ENOSYS;
    return false;
}

uint32_t ui_gpu_upload_image(UiGpu *g, uint32_t image, const uint8_t *rgba, uint64_t len, uint32_t w, uint32_t h) {
    (void)g; (void)image; (void)rgba; (void)len; (void)w; (void)h;
    errno = ENOSYS;
    return 0;
}

void ui_gpu_release_image(UiGpu *g, uint32_t image) {
    (void)g; (void)image;
}

void ui_gpu_set_icon_run_prefix(UiGpu *g, uint32_t count) {
    (void)g; (void)count;
}

UiText *ui_gpu_text(UiGpu *g) {
    (void)g;
    return NULL;
}

bool ui_gpu_save_png(UiGpu *g, const char *path) {
    (void)g; (void)path;
    errno = ENOSYS;
    return false;
}

bool ui_gpu_post_next(UiGpu *g, UiLinuxPostPass fn, void *ctx) {
    (void)g; (void)fn; (void)ctx;
    return false;
}
uint64_t ui_gpu_read_pixels(UiGpu *g, uint8_t *dst, uint64_t dst_cap) {
    (void)g; (void)dst; (void)dst_cap;
    errno = ENOSYS;
    return 0uLL;
}

void ui_gpu_destroy(UiGpu *g) {
    (void)g;
}
#endif

#if UI_LINUX_HAS_TEXT
#include <math.h>
#include <string.h>

// Matches ui.engine.size_pt_to_milli (pkg/ui/gpu/abi.blood) for finite sizes and ft_size_milli (text_linux.c); invalid/non-finite sizes return 0.
static uint16_t ui_linux_size_milli(float size_pt) {
    if (!(size_pt > 0.0f) || !isfinite(size_pt)) return 0u;
    if (size_pt >= 1023.984375f) return 65535u;
    long long sm = llround((double)size_pt * 64.0);
    if (sm < 1) sm = 1;
    return (uint16_t)sm;
}

// Matches get_font (text_linux.c) quarter-pixel sizing from size_milli.
static uint32_t ui_linux_px_q4(uint16_t size_milli, float sc) {
    float pt = (float)size_milli / 64.0f;
    if (pt < 6.0f) pt = 6.0f;
    float q4 = roundf(pt * sc * 4.0f);
    return q4 < 24.0f ? 24u : (q4 > 65535.0f ? 65535u : (uint32_t)q4);
}

static uint64_t ui_measure_fnv1a(const uint8_t *bytes, size_t len) {
    uint64_t hv = 14695981039346656037uLL;
    for (size_t i = 0; i < len; i++) {
        hv = (hv ^ bytes[i]) * 1099511628211uLL;
    }
    return hv == 0uLL ? 1uLL : hv;
}

#define MEASURE_WIDTH_CAP       1024u
#define MEASURE_WIDTH_MAX_BYTES 96u
_Static_assert((MEASURE_WIDTH_CAP & (MEASURE_WIDTH_CAP - 1u)) == 0u, "MEASURE_WIDTH_CAP must be power of two");

typedef struct {
    uint64_t owner_id;
    uint64_t hash;
    float    width_pt;
    uint32_t px_q4;
    uint32_t scale_bits;
    uint16_t size_milli;
    uint8_t  face;
    uint8_t  len;
    bool     used;
    uint8_t  bytes[MEASURE_WIDTH_MAX_BYTES];
} MeasureWidthEntry;

static uint32_t ui_measure_scale_bits(float sc) {
    uint32_t bits = 0u;
    memcpy(&bits, &sc, sizeof(bits));
    return bits;
}

static uint64_t ui_measure_width_hash(
    uint64_t owner_id, const uint8_t *text, size_t text_len,
    uint32_t px_q4, uint32_t scale_bits, uint16_t size_milli, uint8_t face
) {
    uint64_t wh = ui_measure_fnv1a(text, text_len);
    wh = (wh ^ (uint64_t)text_len) * 1099511628211uLL;
    for (uint32_t b = 0u; b < 8u; b++) {
        wh = (wh ^ ((owner_id >> (b * 8u)) & 0xFFuLL)) * 1099511628211uLL;
    }
    for (uint32_t b = 0u; b < 4u; b++) {
        wh = (wh ^ (((uint64_t)px_q4 >> (b * 8u)) & 0xFFuLL)) * 1099511628211uLL;
    }
    for (uint32_t b = 0u; b < 4u; b++) {
        wh = (wh ^ (((uint64_t)scale_bits >> (b * 8u)) & 0xFFuLL)) * 1099511628211uLL;
    }
    wh = (wh ^ (uint64_t)(size_milli & 0xFFu)) * 1099511628211uLL;
    wh = (wh ^ (uint64_t)(size_milli >> 8u)) * 1099511628211uLL;
    wh = (wh ^ (uint64_t)face) * 1099511628211uLL;
    wh = (wh ^ (wh >> 30)) * 0xbf58476d1ce4e5b9uLL;
    wh = (wh ^ (wh >> 27)) * 0x94d049bb133111ebuLL;
    wh ^= wh >> 31;
    return wh == 0uLL ? 1uLL : wh;
}

static uint32_t ui_measure_width_slot(uint64_t wh) {
    return (uint32_t)(wh ^ (wh >> 32)) & (MEASURE_WIDTH_CAP - 1u);
}

static bool ui_measure_width_matches(
    const MeasureWidthEntry *we, uint64_t owner_id, uint64_t wh,
    uint32_t px_q4, uint32_t scale_bits, uint16_t size_milli, uint8_t face,
    const uint8_t *text, size_t text_len
) {
    if (text_len > MEASURE_WIDTH_MAX_BYTES || (!text && text_len > 0u)) return false;
    return we->used && we->owner_id == owner_id && we->hash == wh &&
           we->px_q4 == px_q4 && we->scale_bits == scale_bits &&
           we->size_milli == size_milli && we->face == face &&
           we->len == (uint8_t)text_len &&
           (text_len == 0u || memcmp(we->bytes, text, text_len) == 0);
}

static void ui_measure_width_store(
    MeasureWidthEntry *we, uint64_t owner_id, uint64_t wh, float width_pt,
    uint32_t px_q4, uint32_t scale_bits, uint16_t size_milli, uint8_t face,
    const uint8_t *text, size_t text_len
) {
    if (text_len > MEASURE_WIDTH_MAX_BYTES || (!text && text_len > 0u)) return;
    we->owner_id = owner_id;
    we->hash = wh;
    we->width_pt = width_pt;
    we->px_q4 = px_q4;
    we->scale_bits = scale_bits;
    we->size_milli = size_milli;
    we->face = face;
    we->len = (uint8_t)text_len;
    if (text_len > 0u) memcpy(we->bytes, text, text_len);
    we->used = true;
}

#if UI_LINUX_MEASURE_DIRECT_HB
UI_LINUX_DEP_LIB("harfbuzz");
UI_LINUX_DEP_LIB("fontconfig");
UI_LINUX_DEP_LIB("freetype");
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include <fontconfig/fontconfig.h>
#include "fc_linux.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb.h>
#include <hb-ft.h>
#include "hb_linux.h"

#define MEASURE_PATH_CAP  1024u
#define MEASURE_FONT_CAP  64u
#define MEASURE_REG_CAP   256u

typedef struct {
    char     path[MEASURE_PATH_CAP];
    uint64_t path_hash;
    int      face_ix;
    bool     set;
} MeasureFaceFile;

typedef struct {
    const UiText   *owner;
    uint64_t        id;
    uint8_t         face;
    bool            used;
    MeasureFaceFile file;
} MeasureRegFace;

typedef struct {
    char       path[MEASURE_PATH_CAP];
    uint64_t   path_hash;
    int        face_ix;
    uint32_t   px_q4;
    FT_Face    ft;
    hb_font_t *hb;
    float      bitmap_scale;
    uint64_t   last_use;
    bool       used;
} MeasureSizedFont;

typedef struct {
    bool              inited;
    bool              failed;
    FT_Library        ft;
    hb_buffer_t      *buf;
    hb_buffer_t      *emoji_buf;
    MeasureFaceFile   sys_faces[UI_FACE_USER];
    MeasureFaceFile   fallback;
    MeasureFaceFile   emoji;
    MeasureRegFace    reg_faces[MEASURE_REG_CAP];
    MeasureSizedFont  fonts[MEASURE_FONT_CAP];
    uint64_t          clock;
    uint64_t          next_reg_id;
    MeasureWidthEntry widths[MEASURE_WIDTH_CAP];
} UiMeasureCtx;

static pthread_mutex_t g_measure_mu = PTHREAD_MUTEX_INITIALIZER;
static UiMeasureCtx    g_measure = { 0 };

static int ui_measure_fc_weight(uint32_t w) {
    if (w == UI_FACE_LIGHT) return FC_WEIGHT_LIGHT;
    return w == 0u ? FC_WEIGHT_REGULAR : (w == 1u ? FC_WEIGHT_MEDIUM : (w == 2u ? FC_WEIGHT_SEMIBOLD : FC_WEIGHT_BOLD));
}

static bool ui_measure_fc_find(const char *name, int weight, bool exact, MeasureFaceFile *out) {
    size_t n = 0u;
    if (!ui_fc_find_family(name, weight, exact,
                           out->path, sizeof(out->path), &out->face_ix, &n)) {
        return false;
    }
    out->path_hash = ui_measure_fnv1a((const uint8_t *)out->path, n);
    out->set = true;
    return true;
}

static bool ui_measure_resolve_spec(FT_Library ft, const char *name, size_t len, uint32_t weight, MeasureFaceFile *out) {
    memset(out, 0, sizeof(*out));
    if (memchr(name, '/', len) != NULL) {
        FT_Face probe = NULL;
        if (FT_New_Face(ft, name, 0, &probe) == 0) {
            FT_Done_Face(probe);
            if (len < sizeof(out->path)) {
                memcpy(out->path, name, len);
                out->path[len] = '\0';
                out->path_hash = ui_measure_fnv1a((const uint8_t *)out->path, len);
                out->face_ix = 0;
                out->set = true;
                return true;
            }
        }
        return false;
    }
    int fw = ui_measure_fc_weight(weight == UI_FACE_LIGHT ? UI_FACE_LIGHT : (weight > 3u ? 3u : weight));
    size_t n = 0u;
    if (ui_fc_resolve_name(name, fw, out->path, sizeof(out->path), &out->face_ix, &n)) {
        out->path_hash = ui_measure_fnv1a((const uint8_t *)out->path, n);
        out->set = true;
        return true;
    }
    return false;
}

static bool ui_measure_ensure_init_locked(void) {
    if (g_measure.inited) return !g_measure.failed;
    g_measure.inited = true;
    g_measure.buf = hb_buffer_create();
    g_measure.emoji_buf = hb_buffer_create();
    if (!hb_buffer_allocation_successful(g_measure.buf) ||
        !hb_buffer_allocation_successful(g_measure.emoji_buf) ||
        FT_Init_FreeType(&g_measure.ft) != 0 || !FcInit()) {
        if (g_measure.emoji_buf) { hb_buffer_destroy(g_measure.emoji_buf); g_measure.emoji_buf = NULL; }
        if (g_measure.buf) { hb_buffer_destroy(g_measure.buf); g_measure.buf = NULL; }
        if (g_measure.ft) { FT_Done_FreeType(g_measure.ft); g_measure.ft = NULL; }
        g_measure.failed = true;
        return false;
    }
    for (uint32_t w = 0; w < 4u; w++) {
        ui_measure_fc_find("sans-serif", ui_measure_fc_weight(w), false, &g_measure.sys_faces[w]);
    }
    ui_measure_fc_find("monospace", FC_WEIGHT_REGULAR, false, &g_measure.sys_faces[UI_FACE_MONO]);
    ui_measure_fc_find("sans-serif", FC_WEIGHT_LIGHT, false, &g_measure.sys_faces[UI_FACE_LIGHT]);
    ui_measure_fc_find("monospace", FC_WEIGHT_REGULAR, false, &g_measure.sys_faces[UI_FACE_TABULAR_MONO]);
    if (!ui_measure_fc_find("DejaVu Sans", FC_WEIGHT_REGULAR, true, &g_measure.fallback) &&
        !ui_measure_fc_find("Noto Sans", FC_WEIGHT_REGULAR, true, &g_measure.fallback)) {
        g_measure.fallback = g_measure.sys_faces[0];
    }
    size_t emoji_len = 0u;
    if (ui_fc_find_emoji(g_measure.emoji.path, sizeof(g_measure.emoji.path),
                         &g_measure.emoji.face_ix, &emoji_len)) {
        g_measure.emoji.path_hash = ui_measure_fnv1a((const uint8_t *)g_measure.emoji.path, emoji_len);
        g_measure.emoji.set = true;
    }
    if (!g_measure.sys_faces[0].set) {
        g_measure.failed = true;
        return false;
    }
    return true;
}

static MeasureSizedFont *ui_measure_get_sized_locked(const MeasureFaceFile *ff, uint32_t px_q4) {
    if (!ff || !ff->set) return NULL;
    uint32_t free_ix = MEASURE_FONT_CAP;
    uint32_t cold = MEASURE_FONT_CAP;
    for (uint32_t i = 0; i < MEASURE_FONT_CAP; i++) {
        MeasureSizedFont *e = &g_measure.fonts[i];
        if (e->used && e->px_q4 == px_q4 && e->face_ix == ff->face_ix &&
            e->path_hash == ff->path_hash && strcmp(e->path, ff->path) == 0) {
            e->last_use = ++g_measure.clock;
            return e;
        }
        if (!e->used) {
            if (free_ix == MEASURE_FONT_CAP) free_ix = i;
        } else if (cold == MEASURE_FONT_CAP || e->last_use < g_measure.fonts[cold].last_use) {
            cold = i;
        }
    }
    MeasureSizedFont *slot = &g_measure.fonts[free_ix < MEASURE_FONT_CAP ? free_ix : cold];
    if (slot->used) {
        if (slot->hb) hb_font_destroy(slot->hb);
        if (slot->ft) FT_Done_Face(slot->ft);
        memset(slot, 0, sizeof(*slot));
    }
    FT_Face ft_face = NULL;
    if (FT_New_Face(g_measure.ft, ff->path, ff->face_ix, &ft_face) != 0) return NULL;
    float bitmap_scale = 1.0f;
    if (!ui_ft_set_size(ft_face, px_q4, &bitmap_scale)) {
        FT_Done_Face(ft_face);
        return NULL;
    }
    hb_font_t *hb = hb_ft_font_create_referenced(ft_face);
    if (!hb) {
        FT_Done_Face(ft_face);
        return NULL;
    }
    if (FT_HAS_COLOR(ft_face)) hb_ft_font_set_load_flags(hb, FT_LOAD_COLOR | FT_LOAD_DEFAULT);
    memcpy(slot->path, ff->path, sizeof(slot->path));
    slot->path_hash = ff->path_hash;
    slot->face_ix = ff->face_ix;
    slot->px_q4 = px_q4;
    slot->ft = ft_face;
    slot->hb = hb;
    slot->bitmap_scale = bitmap_scale;
    slot->last_use = ++g_measure.clock;
    slot->used = true;
    return slot;
}

static const MeasureRegFace *ui_measure_find_reg_locked(const UiText *t, uint8_t face) {
    for (uint32_t i = 0u; i < MEASURE_REG_CAP; i++) {
        if (g_measure.reg_faces[i].used &&
            g_measure.reg_faces[i].owner == t &&
            g_measure.reg_faces[i].face == face) {
            return &g_measure.reg_faces[i];
        }
    }
    return NULL;
}

static void ui_measure_clear_widths_for_locked(MeasureWidthEntry *widths, uint64_t owner_id) {
    if (!widths || owner_id == 0uLL) return;
    for (uint32_t i = 0u; i < MEASURE_WIDTH_CAP; i++) {
        if (widths[i].used && widths[i].owner_id == owner_id) {
            widths[i].used = false;
        }
    }
}

static void ui_measure_note_face(const UiText *t, uint32_t face, const uint8_t *spec, uint64_t spec_len, uint32_t weight, bool registered) {
    if (!t || face < UI_FACE_USER || face >= UI_FACE_SLOTS) return;
    pthread_mutex_lock(&g_measure_mu);
    uint32_t slot = MEASURE_REG_CAP;
    uint32_t free_ix = MEASURE_REG_CAP;
    for (uint32_t i = 0; i < MEASURE_REG_CAP; i++) {
        if (g_measure.reg_faces[i].used && g_measure.reg_faces[i].owner == t && g_measure.reg_faces[i].face == (uint8_t)face) {
            slot = i;
            break;
        }
        if (!g_measure.reg_faces[i].used && free_ix == MEASURE_REG_CAP) free_ix = i;
    }
    if (slot < MEASURE_REG_CAP) {
        ui_measure_clear_widths_for_locked(g_measure.widths, g_measure.reg_faces[slot].id);
    }
    if (!registered || !spec || spec_len == 0 || spec_len >= MEASURE_PATH_CAP || memchr(spec, 0, (size_t)spec_len) != NULL) {
        if (slot < MEASURE_REG_CAP) memset(&g_measure.reg_faces[slot], 0, sizeof(g_measure.reg_faces[slot]));
        pthread_mutex_unlock(&g_measure_mu);
        return;
    }
    if (ui_measure_ensure_init_locked()) {
        char name[MEASURE_PATH_CAP];
        memcpy(name, spec, (size_t)spec_len);
        name[spec_len] = '\0';
        MeasureFaceFile ff;
        if (ui_measure_resolve_spec(g_measure.ft, name, (size_t)spec_len, weight, &ff)) {
            uint32_t dst_ix = slot < MEASURE_REG_CAP ? slot : free_ix;
            if (dst_ix < MEASURE_REG_CAP) {
                uint64_t id = ++g_measure.next_reg_id;
                if (id == 0uLL) id = ++g_measure.next_reg_id;
                g_measure.reg_faces[dst_ix].owner = t;
                g_measure.reg_faces[dst_ix].id = id;
                g_measure.reg_faces[dst_ix].face = (uint8_t)face;
                g_measure.reg_faces[dst_ix].used = true;
                g_measure.reg_faces[dst_ix].file = ff;
            }
        } else if (slot < MEASURE_REG_CAP) {
            memset(&g_measure.reg_faces[slot], 0, sizeof(g_measure.reg_faces[slot]));
        }
    }
    pthread_mutex_unlock(&g_measure_mu);
}

static void ui_measure_forget_text(const UiText *t) {
    if (!t) return;
    pthread_mutex_lock(&g_measure_mu);
    for (uint32_t i = 0; i < MEASURE_REG_CAP; i++) {
        if (g_measure.reg_faces[i].used && g_measure.reg_faces[i].owner == t) {
            ui_measure_clear_widths_for_locked(g_measure.widths, g_measure.reg_faces[i].id);
            memset(&g_measure.reg_faces[i], 0, sizeof(g_measure.reg_faces[i]));
        }
    }
    pthread_mutex_unlock(&g_measure_mu);
}

// Single-pass non-rasterizing HarfBuzz width measurement: never calls ui_text_shape or
// ui_text_begin_frame, so it never writes to or wipes the live glyph atlas.
float ui_text_measure(
    UiText *t, float scale, const uint8_t *text, uint64_t text_len,
    float size_pt, uint32_t weight, const uint8_t *family, uint64_t family_len
) {
    if (!t || !text || text_len == 0 || text_len > 1048576u || !isfinite(size_pt) || !(size_pt > 0.0f)) {
        return 0.0f;
    }
    float sc = (isfinite(scale) && scale >= 0.25f) ? scale : 1.0f;
    uint16_t size_milli = ui_linux_size_milli(size_pt);
    if (size_milli == 0u) return 0.0f;
    uint32_t px_q4 = ui_linux_px_q4(size_milli, sc);
    uint8_t face = (uint8_t)(weight < UI_FACE_SLOTS ? weight : 0u);
    bool custom_family = family != NULL && family_len > 0 && family_len < MEASURE_PATH_CAP &&
                         memchr(family, 0, (size_t)family_len) == NULL;

    uint32_t scale_bits = ui_measure_scale_bits(sc);
    uint64_t owner_id = 0uLL;
    uint64_t wh = 0uLL;
    uint32_t wslot = 0u;
    bool cacheable = !custom_family && text_len <= MEASURE_WIDTH_MAX_BYTES;

    pthread_mutex_lock(&g_measure_mu);
    const MeasureRegFace *reg = (!custom_family && face >= UI_FACE_USER)
        ? ui_measure_find_reg_locked(t, face) : NULL;
    if (cacheable) {
        // System faces and unregistered user faces resolve to shared sys_faces entries (id 0);
        // registered user faces carry a monotonic id on MeasureRegFace that changes on rebind.
        owner_id = reg ? reg->id : 0uLL;
        wh = ui_measure_width_hash(owner_id, text, (size_t)text_len, px_q4, scale_bits, size_milli, face);
        wslot = ui_measure_width_slot(wh);
        const MeasureWidthEntry *we = &g_measure.widths[wslot];
        if (ui_measure_width_matches(we, owner_id, wh, px_q4, scale_bits, size_milli, face, text, (size_t)text_len)) {
            float cached = we->width_pt;
            pthread_mutex_unlock(&g_measure_mu);
            return cached;
        }
    }
    if (!ui_measure_ensure_init_locked()) {
        pthread_mutex_unlock(&g_measure_mu);
        return 0.0f;
    }

    MeasureFaceFile custom_ff;
    const MeasureFaceFile *ff = NULL;
    if (custom_family) {
        char fname[MEASURE_PATH_CAP];
        memcpy(fname, family, (size_t)family_len);
        fname[family_len] = '\0';
        uint32_t cw = weight == UI_FACE_LIGHT ? UI_FACE_LIGHT : (weight <= 3u ? weight : 0u);
        if (ui_measure_resolve_spec(g_measure.ft, fname, (size_t)family_len, cw, &custom_ff)) {
            ff = &custom_ff;
        }
    }
    if (!ff) {
        if (face >= UI_FACE_USER) {
            if (custom_family) reg = ui_measure_find_reg_locked(t, face);
            if (reg) ff = &reg->file;
        } else if (g_measure.sys_faces[face].set) {
            ff = &g_measure.sys_faces[face];
        }
        if (!ff) ff = &g_measure.sys_faces[0];
    }

    MeasureSizedFont *fb = ui_measure_get_sized_locked(&g_measure.fallback, px_q4);
    MeasureSizedFont *f = ui_measure_get_sized_locked(ff, px_q4);
    if (!f) {
        pthread_mutex_unlock(&g_measure_mu);
        return 0.0f;
    }
    if (fb && (!fb->used || fb->px_q4 != px_q4 || fb->path_hash != g_measure.fallback.path_hash ||
               fb->face_ix != g_measure.fallback.face_ix || strcmp(fb->path, g_measure.fallback.path) != 0)) {
        fb = NULL;
    }
    if (fb == f) fb = NULL;

    ui_hb_shape_utf8(f->hb, f->ft, g_measure.buf, text, (uint32_t)text_len);
    unsigned int count = 0;
    const hb_glyph_info_t *info = hb_buffer_get_glyph_infos(g_measure.buf, &count);
    const hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(g_measure.buf, &count);
    uint32_t tlen = (uint32_t)text_len;
    MeasureSizedFont *ef = NULL;
    bool ef_tried = false;
    bool has_emoji = g_measure.emoji.set && g_measure.emoji_buf != NULL;
    uint32_t failed_emoji_start = 0u;
    uint32_t failed_emoji_end = 0u;
    double w_px = 0.0;
    for (unsigned int i = 0; i < count; ) {
        uint32_t cl = info[i].cluster;
        uint8_t ch = cl < tlen ? text[cl] : 0u;
        if (ch == '\t' || ch == '\r' || ch == '\n') {
            if (ch == '\t') {
                hb_font_t *shb = f->hb;
                double ssc = (double)f->bitmap_scale;
                hb_codepoint_t sg = 0;
                if (!hb_font_get_nominal_glyph(shb, ' ', &sg) && fb && fb->used) {
                    shb = fb->hb;
                    ssc = (double)fb->bitmap_scale;
                    if (!hb_font_get_nominal_glyph(shb, ' ', &sg)) sg = 0;
                }
                if (sg != 0) w_px += ((double)hb_font_get_glyph_h_advance(shb, sg) / 64.0) * ssc;
            }
            i++;
            continue;
        }
        if (has_emoji && !(cl >= failed_emoji_start && cl < failed_emoji_end)) {
            uint32_t b1 = ui_emoji_span_end(text, tlen, cl, info[i].codepoint == 0u);
            uint32_t next_off = ui_utf8_next_off(text, tlen, cl);
            bool ltr_ok = i == 0u || info[i - 1u].cluster <= cl;
            if (b1 > cl && (b1 == next_off || ltr_ok)) {
                if (!ef_tried) {
                    ef_tried = true;
                    f->last_use = ++g_measure.clock;
                    if (fb && fb->used) fb->last_use = ++g_measure.clock;
                    ef = ui_measure_get_sized_locked(&g_measure.emoji, px_q4);
                    if (ef && !FT_HAS_COLOR(ef->ft)) ef = NULL;
                }
                if (ef) {
                    ui_hb_shape_utf8(ef->hb, ef->ft, g_measure.emoji_buf, text + cl, b1 - cl);
                    unsigned int en = 0;
                    const hb_glyph_info_t *ei = hb_buffer_get_glyph_infos(g_measure.emoji_buf, &en);
                    const hb_glyph_position_t *ep = hb_buffer_get_glyph_positions(g_measure.emoji_buf, &en);
                    uint32_t fail_end = ui_emoji_shape_fail_end(ei, en, text + cl, b1 - cl);
                    if (fail_end == 0u) {
                        for (unsigned int k = 0; k < en; k++) {
                            if (ei[k].codepoint != 0u) {
                                w_px += ((double)ep[k].x_advance / 64.0) * (double)ef->bitmap_scale;
                            }
                        }
                        i++;
                        while (i < count && info[i].cluster >= cl && info[i].cluster < b1) i++;
                        continue;
                    }
                    failed_emoji_start = cl;
                    failed_emoji_end = cl + fail_end;
                }
            }
        }
        if (info[i].codepoint == 0u) {
            uint32_t cp = ui_utf8_scalar_at(text, tlen, cl);
            if (ui_is_emoji_ignorable(cp)) {
                i++;
                continue;
            }
            if (fb && fb->used) {
                FT_UInt fg = FT_Get_Char_Index(fb->ft, cp);
                if (fg != 0u && FT_Load_Glyph(fb->ft, fg, FT_LOAD_DEFAULT | FT_LOAD_TARGET_LIGHT) == 0) {
                    w_px += ((double)fb->ft->glyph->advance.x / 64.0) * (double)fb->bitmap_scale;
                    i++;
                    continue;
                }
            }
        }
        w_px += ((double)pos[i].x_advance / 64.0) * (double)f->bitmap_scale;
        i++;
    }
    float out_pt = w_px > 0.0 ? (float)(w_px / (double)sc) : 0.0f;
    if (cacheable) {
        ui_measure_width_store(
            &g_measure.widths[wslot], owner_id, wh, out_pt,
            px_q4, scale_bits, size_milli, face, text, (size_t)text_len
        );
    }
    pthread_mutex_unlock(&g_measure_mu);
    return out_pt;
}

#else
// Test-only headerless fallback compiled when -DUI_LINUX_HAS_TEXT=1 is forced without HarfBuzz/
// FreeType/Fontconfig headers (e.g. mock ui_text_shape outside-judge tests), or when
// -DUI_LINUX_MEASURE_DIRECT_HB=0 is explicitly defined. Real desktop builds always use the direct
// single-pass HarfBuzz measurer above.
//
// g_mock_widths and g_mock_owners are test-only, unsynchronized, and have no forget/rebind hook;
// callers reset them between test cases. This UI_MAX_WINDOWS-sized side table stays in
// wgpu_linux.c rather than on UiText so mock tests can pass fake or custom-defined UiText * handles
// without linking text_linux.c or touching ui_linux.h.
typedef struct {
    const UiText *owners[UI_MAX_WINDOWS];
    uint64_t      ids[UI_MAX_WINDOWS];
    uint32_t      next_slot;
    uint64_t      next_id;
} MeasureMockOwners;

static MeasureWidthEntry g_mock_widths[MEASURE_WIDTH_CAP] = { 0 };
static MeasureMockOwners g_mock_owners = { 0 };

static uint64_t ui_measure_mock_owner_id(MeasureMockOwners *tab, const UiText *t) {
    for (uint32_t i = 0u; i < UI_MAX_WINDOWS; i++) {
        if (tab->ids[i] != 0uLL && tab->owners[i] == t) return tab->ids[i];
    }
    uint32_t dst = tab->next_slot % UI_MAX_WINDOWS;
    tab->next_slot = (dst + 1u) % UI_MAX_WINDOWS;
    uint64_t id = ++tab->next_id;
    if (id == 0uLL) id = ++tab->next_id;
    tab->owners[dst] = t;
    tab->ids[dst] = id;
    return id;
}

static uint32_t ui_linux_utf8_scalars(const uint8_t *s, uint64_t len) {
    uint32_t n = 0;
    for (uint64_t i = 0; i < len; i++) {
        if ((s[i] & 0xC0u) != 0x80u) n++;
    }
    return n;
}

static bool ui_linux_measure_visible(
    UiText *t, float sc, uint8_t face, uint16_t size_milli,
    const uint8_t *s, uint32_t len, float *out_pt
) {
    // Clamp size_milli >= 384 (6.0 pt, matching text_linux.c's get_font floor) so box_h = 1.5 * real_pt
    // stays strictly below (size_milli / 64.0) * 2.2 even when caller passes size_pt <= 4.09 pt.
    uint16_t eff_sm = size_milli < 384u ? 384u : size_milli;
    float real_pt = (float)eff_sm / 64.0f;
    double need_w = (double)len * (double)real_pt * 2.0 + 512.0;
    float box_w = need_w > 1048576.0 ? 1048576.0f : (float)need_w;
    float box_h = real_pt * 1.5f;
    float q_pt = 0.25f / sc;
    double sum_lead = 0.0;
    double sum_trail = 0.0;
    for (uint32_t k = 0; k < 4u; k++) {
        TextRun tr;
        memset(&tr, 0, sizeof(tr));
        tr.rect = (blood_f32x4){ (float)k * q_pt, 0.0f, box_w, box_h };
        tr.byte_off = 0u;
        tr.byte_len = len;
        tr.size_milli = eff_sm;
        tr.rgba[3] = 255u;
        tr.face = face;
        tr.align = 0u;
        tr.loose = 1.0f;
        GlyphInst gi;
        memset(&gi, 0, sizeof(gi));
        ClipRect dummy_clip;
        uint32_t dummy_cn = 0u;
        uint32_t wrote = ui_text_shape(t, &tr, 1u, s, len, false, &gi, 0u, 1u, &dummy_clip, &dummy_cn, 1u, 0u);
        if (wrote == 0u && k == 0u) {
            ui_text_begin_frame(t);
            dummy_cn = 0u;
            wrote = ui_text_shape(t, &tr, 1u, s, len, false, &gi, 0u, 1u, &dummy_clip, &dummy_cn, 1u, 0u);
        }
        if (wrote == 0u) return false;
        sum_lead += (double)gi.pos[0];

        tr.align = 2u;
        GlyphInst gi_r;
        memset(&gi_r, 0, sizeof(gi_r));
        dummy_cn = 0u;
        if (ui_text_shape(t, &tr, 1u, s, len, false, &gi_r, 0u, 1u, &dummy_clip, &dummy_cn, 1u, 0u) == 0u) return false;
        sum_trail += (double)gi_r.pos[0];
    }
    double tw_px = (double)box_w * (double)sc - 0.25 * (sum_trail - sum_lead);
    double w_pt = tw_px / (double)sc;
    *out_pt = w_pt > 0.0 ? (float)w_pt : 0.0f;
    return true;
}

float ui_text_measure(
    UiText *t, float scale, const uint8_t *text, uint64_t text_len,
    float size_pt, uint32_t weight, const uint8_t *family, uint64_t family_len
) {
    if (!t || !text || text_len == 0 || text_len > 1048576u || !isfinite(size_pt) || !(size_pt > 0.0f)) {
        return 0.0f;
    }
    float sc = (isfinite(scale) && scale >= 0.25f) ? scale : 1.0f;
    uint16_t size_milli = ui_linux_size_milli(size_pt);
    if (size_milli == 0u) return 0.0f;
    if (size_milli < 384u) size_milli = 384u;
    uint8_t face = (uint8_t)(weight < UI_FACE_SLOTS ? weight : 0u);
    if (family && family_len == 9u && memcmp(family, "monospace", 9u) == 0) {
        face = UI_FACE_MONO;
    }
    uint32_t px_q4 = ui_linux_px_q4(size_milli, sc);
    uint32_t scale_bits = ui_measure_scale_bits(sc);
    uint64_t owner_id = 0uLL;
    uint64_t wh = 0uLL;
    uint32_t wslot = 0u;
    if (text_len <= MEASURE_WIDTH_MAX_BYTES) {
        // Assign per-UiText ids even for system faces (unlike the direct-HB path, which shares
        // 0uLL across windows) because mock ui_text_shape callbacks may customize system-face
        // widths per UiText instance.
        owner_id = ui_measure_mock_owner_id(&g_mock_owners, t);
        wh = ui_measure_width_hash(owner_id, text, (size_t)text_len, px_q4, scale_bits, size_milli, face);
        wslot = ui_measure_width_slot(wh);
        const MeasureWidthEntry *we = &g_mock_widths[wslot];
        if (ui_measure_width_matches(we, owner_id, wh, px_q4, scale_bits, size_milli, face, text, (size_t)text_len)) {
            return we->width_pt;
        }
    }
    float out_pt = 0.0f;
    if (!ui_linux_measure_visible(t, sc, face, size_milli, text, (uint32_t)text_len, &out_pt)) {
        static const uint8_t ii[2] = { 'I', 'I' };
        float w_ii = 0.0f;
        if (!ui_linux_measure_visible(t, sc, face, size_milli, ii, 2u, &w_ii)) return 0.0f;
        if (text_len <= 256u) {
            uint8_t bracket[260];
            bracket[0] = 'I';
            memcpy(bracket + 1, text, (size_t)text_len);
            bracket[text_len + 1] = 'I';
            float w_br = 0.0f;
            if (!ui_linux_measure_visible(t, sc, face, size_milli, bracket, (uint32_t)text_len + 2u, &w_br)) return 0.0f;
            out_pt = w_br > w_ii ? (w_br - w_ii) : 0.0f;
        } else {
            static const uint8_t isi[3] = { 'I', ' ', 'I' };
            float w_isi = 0.0f;
            if (!ui_linux_measure_visible(t, sc, face, size_milli, isi, 3u, &w_isi) || !(w_isi > w_ii)) return 0.0f;
            out_pt = (w_isi - w_ii) * (float)ui_linux_utf8_scalars(text, text_len);
        }
    }
    if (text_len <= MEASURE_WIDTH_MAX_BYTES) {
        ui_measure_width_store(
            &g_mock_widths[wslot], owner_id, wh, out_pt,
            px_q4, scale_bits, size_milli, face, text, (size_t)text_len
        );
    }
    return out_pt;
}
#endif
#else
#include <errno.h>

float ui_text_measure(
    UiText *t, float scale, const uint8_t *text, uint64_t text_len,
    float size_pt, uint32_t weight, const uint8_t *family, uint64_t family_len
) {
    (void)t; (void)scale; (void)text; (void)text_len;
    (void)size_pt; (void)weight; (void)family; (void)family_len;
    errno = ENOSYS;
    return 0.0f;
}
#endif

uint64_t ui_gpu_render(
    UiGpu *g,
    const QuadInst *quads, uint32_t quad_count,
    const TextRun *runs, uint32_t run_count,
    const uint8_t *text_bytes, uint64_t text_len,
    const StrokeInst *strokes, uint32_t stroke_count,
    const ImageInst *images, uint32_t image_count,
    const ClipRect *clips, uint32_t clip_count,
    float sidebar_w_pt
) {
    return ui_gpu_render_scene(g, NULL, 0, quads, quad_count, runs, run_count, text_bytes, text_len,
                               strokes, stroke_count, images, image_count, clips, clip_count, sidebar_w_pt);
}

void ui_linux_measure_note_face(
    const UiText *t, uint32_t face, const uint8_t *spec, uint64_t spec_len,
    uint32_t weight, bool registered) {
#if UI_LINUX_HAS_TEXT && UI_LINUX_MEASURE_DIRECT_HB
    ui_measure_note_face(t, face, spec, spec_len, weight, registered);
#else
    (void)t; (void)face; (void)spec; (void)spec_len; (void)weight;
    (void)registered;
#endif
}

void ui_linux_measure_forget_text(const UiText *t) {
#if UI_LINUX_HAS_TEXT && UI_LINUX_MEASURE_DIRECT_HB
    ui_measure_forget_text(t);
#else
    (void)t;
#endif
}
