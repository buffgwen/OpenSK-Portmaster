/* PortMaster GLES texture, render-target surface and buffer cache for the SceGxm shim. */
#include "gles_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>

#include <osk/texture.h>
#include "platform/portmaster.h"

#ifndef GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT3_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#endif
#ifndef GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif
#ifndef GL_COMPRESSED_RED_RGTC1_EXT
#define GL_COMPRESSED_RED_RGTC1_EXT 0x8DBB
#endif
#ifndef GL_COMPRESSED_RG_RGTC2_EXT
#define GL_COMPRESSED_RG_RGTC2_EXT 0x8DBD
#endif
#ifndef GL_TEXTURE_LOD_BIAS
#define GL_TEXTURE_LOD_BIAS 0x8501
#endif

/* ---- GL extension facts ------------------------------------------------------------------------ */
static int s_ext_known, s_has_s3tc, s_has_rgtc, s_has_half_cb, s_has_float_cb, s_has_lod_bias, s_has_half_linear, s_has_discard;
static void ext_check(void)
{
    if (s_ext_known) return;
    s_ext_known = 1;
    const char *e = (const char *)glGetString(GL_EXTENSIONS);
    if (!e) return;
    s_has_s3tc = strstr(e, "GL_EXT_texture_compression_s3tc") != NULL || strstr(e, "GL_ANGLE_texture_compression_dxt5") != NULL;
    s_has_rgtc = strstr(e, "GL_EXT_texture_compression_rgtc") != NULL;
    s_has_half_cb = strstr(e, "GL_EXT_color_buffer_half_float") != NULL;
    s_has_float_cb = strstr(e, "GL_EXT_color_buffer_float") != NULL;
    s_has_lod_bias = strstr(e, "GL_EXT_texture_lod_bias") != NULL;
    s_has_discard = strstr(e, "EXT_discard_framebuffer") != NULL;
    /* half-float linear filtering: OES extension on ES 3.0, core since ES 3.1 */
    s_has_half_linear = strstr(e, "OES_texture_half_float_linear") != NULL;
    {
        const char *v = (const char *)glGetString(GL_VERSION);
        if (v && strstr(v, "OpenGL ES 3.1")) s_has_half_linear = 1;
        if (v && strstr(v, "OpenGL ES 3.2")) s_has_half_linear = 1;
    }
    if (getenv("OSK_PM_FORCE_CPU_BC")) s_has_s3tc = s_has_rgtc = 0; /* debug/workaround: always CPU-decode BC */
    PM_LOGI("GL %s / %s: s3tc=%d rgtc=%d half_cb=%d float_cb=%d lod_bias=%d half_lin=%d discard=%d", glGetString(GL_VERSION), glGetString(GL_RENDERER),
            s_has_s3tc, s_has_rgtc, s_has_half_cb, s_has_float_cb, s_has_lod_bias, s_has_half_linear, s_has_discard);
}

/* ---- format information ------------------------------------------------------------------------ */
typedef struct FmtInfo {
    int is_bc;
    int bc_kind;    /* 1..5 */
    int elem_bytes; /* bytes per texel or per BC block */
    int bw, bh;     /* texel block size */
    GLint internal, format, type;
    int swz[4];
    int native_comp;
} FmtInfo;

static void swz_identity(FmtInfo *f) { f->swz[0] = GL_RED; f->swz[1] = GL_GREEN; f->swz[2] = GL_BLUE; f->swz[3] = GL_ALPHA; }

static int fmt_info(u32 fmt, FmtInfo *f)
{
    ext_check();
    memset(f, 0, sizeof *f);
    f->bw = f->bh = 1;
    swz_identity(f);
    switch (fmt) {
    case SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR:
        f->elem_bytes = 4;
        f->internal = GL_RGBA8; f->format = GL_RGBA; f->type = GL_UNSIGNED_BYTE;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1BGR:
        f->elem_bytes = 4;
        f->internal = GL_RGBA8; f->format = GL_RGBA; f->type = GL_UNSIGNED_BYTE;
        f->swz[3] = GL_ONE;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_U8_R111:
        f->elem_bytes = 1;
        f->internal = GL_R8; f->format = GL_RED; f->type = GL_UNSIGNED_BYTE;
        f->swz[0] = f->swz[1] = f->swz[2] = GL_ONE;
        f->swz[3] = GL_RED;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_U8_RRRR:
        f->elem_bytes = 1;
        f->internal = GL_R8; f->format = GL_RED; f->type = GL_UNSIGNED_BYTE;
        f->swz[0] = f->swz[1] = f->swz[2] = f->swz[3] = GL_RED;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_U8_1RRR:
        f->elem_bytes = 1;
        f->internal = GL_R8; f->format = GL_RED; f->type = GL_UNSIGNED_BYTE;
        f->swz[0] = f->swz[1] = f->swz[2] = GL_RED;
        f->swz[3] = GL_ONE;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_U5U6U5_RGB:
        f->elem_bytes = 2;
        f->internal = GL_RGB565; f->format = GL_RGB; f->type = GL_UNSIGNED_SHORT_5_6_5;
        f->swz[3] = GL_ONE;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_F16F16_00GR:
        f->elem_bytes = 4;
        f->internal = GL_RG16F; f->format = GL_RG; f->type = GL_HALF_FLOAT;
        f->swz[2] = GL_ZERO;
        f->swz[3] = GL_ZERO;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR:
        f->is_bc = 1; f->bc_kind = 1; f->elem_bytes = 8; f->bw = f->bh = 4;
        f->native_comp = s_has_s3tc;
        f->internal = GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_UBC2_ABGR:
        f->is_bc = 1; f->bc_kind = 2; f->elem_bytes = 16; f->bw = f->bh = 4;
        f->native_comp = s_has_s3tc;
        f->internal = GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR:
        f->is_bc = 1; f->bc_kind = 3; f->elem_bytes = 16; f->bw = f->bh = 4;
        f->native_comp = s_has_s3tc;
        f->internal = GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_UBC4_1RRR:
        f->is_bc = 1; f->bc_kind = 4; f->elem_bytes = 8; f->bw = f->bh = 4;
        f->native_comp = s_has_rgtc;
        f->internal = GL_COMPRESSED_RED_RGTC1_EXT;
        f->swz[0] = f->swz[1] = f->swz[2] = GL_RED;
        f->swz[3] = GL_ONE;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_UBC4_R111: /* bc_kind 6: BC4 value in alpha, RGB white */
        f->is_bc = 1; f->bc_kind = 6; f->elem_bytes = 8; f->bw = f->bh = 4;
        f->native_comp = s_has_rgtc;
        f->internal = GL_COMPRESSED_RED_RGTC1_EXT;
        f->swz[0] = f->swz[1] = f->swz[2] = GL_ONE;
        f->swz[3] = GL_RED;
        return 1;
    case SCE_GXM_TEXTURE_FORMAT_UBC5_00GR:
        f->is_bc = 1; f->bc_kind = 5; f->elem_bytes = 16; f->bw = f->bh = 4;
        f->native_comp = s_has_rgtc;
        f->internal = GL_COMPRESSED_RG_RGTC2_EXT;
        f->swz[2] = GL_ZERO;
        f->swz[3] = GL_ZERO;
        return 1;
    default:
        return 0;
    }
}

static u32 fmt_level_size(const FmtInfo *f, u32 w, u32 h, u32 level)
{
    u32 lw = w >> level, lh = h >> level;
    if (!lw) lw = 1;
    if (!lh) lh = 1;
    u32 ew = f->is_bc ? (lw + (u32)f->bw - 1u) / (u32)f->bw : lw;
    u32 eh = f->is_bc ? (lh + (u32)f->bh - 1u) / (u32)f->bh : lh;
    return ew * eh * (u32)f->elem_bytes;
}

static u32 fmt_level_offset(const FmtInfo *f, u32 w, u32 h, u32 level)
{
    u32 off = 0;
    for (u32 i = 0; i < level; i++) off += fmt_level_size(f, w, h, i);
    return off;
}

static u32 max_mips(u32 w, u32 h)
{
    u32 m = w > h ? w : h, n = 0;
    while (m) { m >>= 1; n++; }
    return n ? n : 1;
}

static u32 cube_face_stride(const FmtInfo *f, u32 w, u32 h)
{
    const u32 full = max_mips(w, h);
    u32 bytes = fmt_level_offset(f, w, h, full);
    const int bw_big = f->is_bc && f->bw > 1;
    const u32 side = (bw_big || f->elem_bytes == 1) ? 32u : f->elem_bytes <= 4 ? 16u : 8u;
    if (w >= side && h >= side) bytes = (bytes + 2047u) & ~2047u;
    return bytes;
}

/* ---- large CPU scratch buffer for unswizzling / decoding --------------------------------------- */
static u8 *s_scratch, *s_scratch2;
static size_t s_scratch_cap, s_scratch2_cap;

static u8 *scratch_get_buf(u8 **buf, size_t *cap, size_t n)
{
    if (n > *cap) {
        size_t nc = *cap ? *cap : (1u << 20);
        while (nc < n) nc *= 2;
        u8 *p = (u8 *)realloc(*buf, nc);
        if (!p) return NULL;
        *buf = p;
        *cap = nc;
    }
    return *buf;
}
static u8 *scratch_get(size_t n) { return scratch_get_buf(&s_scratch, &s_scratch_cap, n); }
static u8 *scratch2_get(size_t n) { return scratch_get_buf(&s_scratch2, &s_scratch2_cap, n); }

/* ---- BC decoding fallback ---------------------------------------------------------------------- */
static void rgb565(u16 c, u8 *r, u8 *g, u8 *b)
{
    u32 rr = (c >> 11) & 31u, gg = (c >> 5) & 63u, bb = c & 31u;
    *r = (u8)((rr << 3) | (rr >> 2));
    *g = (u8)((gg << 2) | (gg >> 4));
    *b = (u8)((bb << 3) | (bb >> 2));
}

static void bc_color_block(const u8 *src, int dxt3_four_color, u8 out[16][4])
{
    u16 c0 = (u16)(src[0] | (src[1] << 8));
    u16 c1 = (u16)(src[2] | (src[3] << 8));
    u8 pal[4][4];
    rgb565(c0, &pal[0][0], &pal[0][1], &pal[0][2]);
    pal[0][3] = 255;
    rgb565(c1, &pal[1][0], &pal[1][1], &pal[1][2]);
    pal[1][3] = 255;
    if (c0 > c1 || dxt3_four_color) {
        for (int k = 0; k < 3; k++) {
            pal[2][k] = (u8)((2 * pal[0][k] + pal[1][k]) / 3);
            pal[3][k] = (u8)((pal[0][k] + 2 * pal[1][k]) / 3);
        }
        pal[2][3] = pal[3][3] = 255;
    } else {
        for (int k = 0; k < 3; k++) pal[2][k] = (u8)((pal[0][k] + pal[1][k]) / 2);
        pal[2][3] = 255;
        pal[3][0] = pal[3][1] = pal[3][2] = 0;
        pal[3][3] = 0;
    }
    u32 bits = (u32)src[4] | ((u32)src[5] << 8) | ((u32)src[6] << 16) | ((u32)src[7] << 24);
    for (int i = 0; i < 16; i++) {
        const u8 *p = pal[(bits >> (2 * i)) & 3u];
        out[i][0] = p[0]; out[i][1] = p[1]; out[i][2] = p[2]; out[i][3] = p[3];
    }
}

static void bc_alpha_block(const u8 *src, u8 out[16])
{
    u64 bits = 0; /* 16 indices x 3 bits = 48 bits */
    for (int i = 0; i < 6; i++) bits |= (u64)src[2 + i] << (8 * i);
    u8 a0 = src[0], a1 = src[1];
    u8 pal[8];
    pal[0] = a0;
    pal[1] = a1;
    if (a0 > a1) {
        for (int i = 0; i < 6; i++) pal[2 + i] = (u8)(((6 - i) * a0 + (1 + i) * a1) / 7);
    } else {
        for (int i = 0; i < 4; i++) pal[2 + i] = (u8)(((4 - i) * a0 + (1 + i) * a1) / 5);
        pal[6] = 0;
        pal[7] = 255;
    }
    for (int i = 0; i < 16; i++) {
        u32 code = (bits >> (3 * i)) & 7u;
        out[i] = pal[code];
    }
}

static void bc4_block(const u8 *src, u8 out[16])
{
    bc_alpha_block(src, out);
}

static void decode_bc(const FmtInfo *f, const u8 *blocks, u32 bw, u32 bh, u32 lw, u32 lh, u8 *rgba)
{
    u8 pixels[16][4];
    u8 alpha[16], red[16], green[16];
    for (u32 by = 0; by < bh; by++) {
        for (u32 bx = 0; bx < bw; bx++) {
            const u8 *blk = blocks + ((size_t)by * bw + bx) * (u32)f->elem_bytes;
            memset(pixels, 0, sizeof pixels);
            switch (f->bc_kind) {
            case 1: bc_color_block(blk, 0, pixels); break;
            case 2: {
                const u8 *a = blk;
                const u8 *c = blk + 8;
                bc_color_block(c, 1, pixels);
                for (int i = 0; i < 16; i++) {
                    u32 nib = (a[i / 2] >> ((i & 1) * 4)) & 15u;
                    pixels[i][3] = (u8)(nib * 17u);
                }
                break;
            }
            case 3: {
                bc_alpha_block(blk, alpha);
                bc_color_block(blk + 8, 1, pixels);
                for (int i = 0; i < 16; i++) pixels[i][3] = alpha[i];
                break;
            }
            case 4: {
                bc4_block(blk, red);
                for (int i = 0; i < 16; i++) {
                    pixels[i][0] = red[i]; pixels[i][1] = red[i]; pixels[i][2] = red[i]; pixels[i][3] = 255;
                }
                break;
            }
            case 6: { /* UBC4_R111: white * coverage */
                bc4_block(blk, red);
                for (int i = 0; i < 16; i++) {
                    pixels[i][0] = 255; pixels[i][1] = 255; pixels[i][2] = 255; pixels[i][3] = red[i];
                }
                break;
            }
            case 5: {
                bc4_block(blk, red);
                bc4_block(blk + 8, green);
                for (int i = 0; i < 16; i++) {
                    pixels[i][0] = red[i]; pixels[i][1] = green[i]; pixels[i][2] = 0; pixels[i][3] = 0;
                }
                break;
            }
            default: break;
            }
            for (u32 py = 0; py < (u32)f->bh; py++) {
                u32 y = by * (u32)f->bh + py;
                if (y >= lh) break;
                for (u32 px = 0; px < (u32)f->bw; px++) {
                    u32 x = bx * (u32)f->bw + px;
                    if (x >= lw) break;
                    u8 *d = rgba + ((size_t)y * lw + x) * 4u;
                    const u8 *s = pixels[py * (u32)f->bw + px];
                    d[0] = s[0]; d[1] = s[1]; d[2] = s[2]; d[3] = s[3];
                }
            }
        }
    }
}

/* ---- texture cache ----------------------------------------------------------------------------- */
typedef struct PmTexture {
    struct PmTexture *next;
    const void *data;
    u32 w, h, mips, fmt;
    u8 layout;
    GLuint tex;
    GLenum target;
    int dirty;
} PmTexture;

#define PM_TEX_BUCKETS 4096u
static PmTexture *s_tex[PM_TEX_BUCKETS];

static u32 tex_hash(const void *data, u32 w, u32 h, u32 mips, u32 fmt, u8 layout)
{
    u64 hsh = ((u64)(uintptr_t)data >> 4) * 0x9E3779B97F4A7C15ull;
    hsh ^= ((u64)w << 32) ^ ((u64)h << 16) ^ ((u64)mips << 8) ^ ((u64)fmt << 2) ^ layout;
    hsh ^= hsh >> 32;
    hsh *= 0x85EBCA6B79F165A7ull;
    hsh ^= hsh >> 29;
    return (u32)hsh & (PM_TEX_BUCKETS - 1u);
}

static PmTexture *tex_find(const void *data, u32 w, u32 h, u32 mips, u32 fmt, u8 layout, int create)
{
    u32 b = tex_hash(data, w, h, mips, fmt, layout);
    for (PmTexture *e = s_tex[b]; e; e = e->next) {
        if (e->data == data && e->w == w && e->h == h && e->mips == mips && e->fmt == fmt && e->layout == layout) return e;
    }
    if (!create) return NULL;
    PmTexture *e = (PmTexture *)calloc(1, sizeof *e);
    if (!e) return NULL;
    e->data = data; e->w = w; e->h = h; e->mips = mips; e->fmt = fmt; e->layout = layout;
    e->dirty = 1;
    e->next = s_tex[b];
    s_tex[b] = e;
    return e;
}

static void set_tex_swizzle(GLenum target, const GLint s[4])
{
    glTexParameteri(target, GL_TEXTURE_SWIZZLE_R, s[0]);
    glTexParameteri(target, GL_TEXTURE_SWIZZLE_G, s[1]);
    glTexParameteri(target, GL_TEXTURE_SWIZZLE_B, s[2]);
    glTexParameteri(target, GL_TEXTURE_SWIZZLE_A, s[3]);
}

static int upload_texture_impl(GLuint tex, GLenum target, const SceGxmTexture *t, int override_kind)
{
    /* override_kind: 0 normal, 1 force RG16F, 2 force RGBA16F (expand), 3 force RGBA8 (decode half) */
    FmtInfo fi;
    if (!fmt_info(t->format, &fi)) {
        PM_LOGE("unsupported texture format %u", t->format);
        return 0;
    }
    ext_check();
    u32 levels = t->mip_count ? t->mip_count : 1u;
    const u32 maxl = max_mips(t->width, t->height);
    if (levels > maxl) levels = maxl;
    const int cube = t->layout == 3;
    const int swizzled = (t->layout == 0 || t->layout == 3);
    const u32 faces = cube ? 6u : 1u;
    const u32 face_stride = cube ? cube_face_stride(&fi, t->width, t->height) : 0;

    if (t->format == SCE_GXM_TEXTURE_FORMAT_F16F16_00GR && override_kind) {
        /* initialized shadow-map surface in an alternate GL format */
        u32 w = t->width, h = t->height;
        size_t raw_bytes = (size_t)w * h * 4u;
        size_t out_bytes = override_kind == 2 ? (size_t)w * h * 8u : override_kind == 3 ? (size_t)w * h * 4u : 0;
        size_t total = raw_bytes + out_bytes;
        u8 *base = scratch_get(total ? total : 1u);
        if (!base) return 0;
        u8 *raw = base;
        if (swizzled) {
            /* unswizzle level 0 (RG half pairs) */
            const u8 *src = (const u8 *)t->data;
            for (u32 y = 0; y < h; y++)
                for (u32 x = 0; x < w; x++) {
                    u32 si = gfx_tl_swizzle_index(x, y, w, h);
                    memcpy(raw + ((size_t)y * w + x) * 4u, src + (size_t)si * 4u, 4u);
                }
        } else {
            memcpy(raw, t->data, raw_bytes);
        }
        if (override_kind == 1) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, (GLsizei)w, (GLsizei)h, 0, GL_RG, GL_HALF_FLOAT, raw);
        } else if (override_kind == 2) {
            u16 *out = (u16 *)(base + raw_bytes);
            const u16 *in = (const u16 *)raw;
            for (u32 i = 0; i < w * h; i++) {
                out[i * 4 + 0] = in[i * 2 + 0];
                out[i * 4 + 1] = in[i * 2 + 1];
                out[i * 4 + 2] = 0;
                out[i * 4 + 3] = 0;
            }
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_HALF_FLOAT, out);
        } else {
            u8 *out = base + raw_bytes;
            const u16 *in = (const u16 *)raw;
            for (u32 i = 0; i < w * h; i++) {
                f32 r = pm_half_to_float(in[i * 2 + 0]);
                f32 g = pm_half_to_float(in[i * 2 + 1]);
                if (r < 0) r = 0;
                if (r > 1) r = 1;
                if (g < 0) g = 0;
                if (g > 1) g = 1;
                out[i * 4 + 0] = (u8)(r * 255.0f + 0.5f);
                out[i * 4 + 1] = (u8)(g * 255.0f + 0.5f);
                out[i * 4 + 2] = 0;
                out[i * 4 + 3] = 0;
            }
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, out);
        }
        (void)tex;
        return 1;
    }

    for (u32 face = 0; face < faces; face++) {
        const u8 *fbase = (const u8 *)t->data + (size_t)face * face_stride;
        for (u32 l = 0; l < levels; l++) {
            u32 lw = t->width >> l, lh = t->height >> l;
            if (!lw) lw = 1;
            if (!lh) lh = 1;
            u32 ew = fi.is_bc ? (lw + (u32)fi.bw - 1u) / (u32)fi.bw : lw;
            u32 eh = fi.is_bc ? (lh + (u32)fi.bh - 1u) / (u32)fi.bh : lh;
            u32 level_bytes = ew * eh * (u32)fi.elem_bytes;
            u8 *lin = scratch_get(level_bytes ? level_bytes : 1);
            if (!lin) return 0;
            if (swizzled) {
                const u8 *src = fbase + fmt_level_offset(&fi, t->width, t->height, l);
                /* word-at-a-time unswizzle (a memcpy call per texel dominates load time on
                 * the G31's small cores for big textures) */
                if (fi.elem_bytes == 4) {
                    const u32 *s4 = (const u32 *)src;
                    u32 *d4 = (u32 *)lin;
                    for (u32 y = 0; y < eh; y++)
                        for (u32 x = 0; x < ew; x++) d4[(size_t)y * ew + x] = s4[gfx_tl_swizzle_index(x, y, ew, eh)];
                } else if (fi.elem_bytes == 2) {
                    const u16 *s2 = (const u16 *)src;
                    u16 *d2 = (u16 *)lin;
                    for (u32 y = 0; y < eh; y++)
                        for (u32 x = 0; x < ew; x++) d2[(size_t)y * ew + x] = s2[gfx_tl_swizzle_index(x, y, ew, eh)];
                } else if (fi.elem_bytes == 1) {
                    for (u32 y = 0; y < eh; y++)
                        for (u32 x = 0; x < ew; x++) lin[(size_t)y * ew + x] = src[gfx_tl_swizzle_index(x, y, ew, eh)];
                } else if (fi.elem_bytes == 8) {
                    const u64 *s8 = (const u64 *)src;
                    u64 *d8 = (u64 *)lin;
                    for (u32 y = 0; y < eh; y++)
                        for (u32 x = 0; x < ew; x++) d8[(size_t)y * ew + x] = s8[gfx_tl_swizzle_index(x, y, ew, eh)];
                } else if (fi.elem_bytes == 16) {
                    const u64 *s8 = (const u64 *)src;
                    u64 *d8 = (u64 *)lin;
                    for (u32 y = 0; y < eh; y++)
                        for (u32 x = 0; x < ew; x++) {
                            u32 si = gfx_tl_swizzle_index(x, y, ew, eh) * 2u;
                            u64 *dp = d8 + ((size_t)y * ew + x) * 2u;
                            dp[0] = s8[si];
                            dp[1] = s8[si + 1];
                        }
                } else {
                    for (u32 y = 0; y < eh; y++)
                        for (u32 x = 0; x < ew; x++) {
                            u32 si = gfx_tl_swizzle_index(x, y, ew, eh);
                            memcpy(lin + ((size_t)y * ew + x) * (u32)fi.elem_bytes, src + (size_t)si * (u32)fi.elem_bytes,
                                   (size_t)fi.elem_bytes);
                        }
                }
            } else if (l == 0) {
                const u8 *src = fbase;
                u32 rowelems = (lw + 7u) & ~7u;
                u32 pitch_bytes;
                if (fi.is_bc) pitch_bytes = (rowelems / 4u ? rowelems / 4u : 1u) * (u32)fi.elem_bytes;
                else pitch_bytes = rowelems * (u32)fi.elem_bytes;
                u32 rowbytes = ew * (u32)fi.elem_bytes;
                for (u32 y = 0; y < eh; y++) memcpy(lin + (size_t)y * rowbytes, src + (size_t)y * pitch_bytes, rowbytes);
            } else {
                memset(lin, 0, level_bytes);
            }
            GLenum tgt = cube ? (GLenum)(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face) : GL_TEXTURE_2D;
            if (fi.is_bc && !fi.native_comp) {
                u8 *rgba = scratch2_get((size_t)lw * lh * 4u);
                if (!rgba) return 0;
                decode_bc(&fi, lin, ew, eh, lw, lh, rgba);
                GLint ifmt = (override_kind == 3) ? GL_RGBA8 : GL_RGBA8;
                glTexImage2D(tgt, (GLint)l, ifmt, (GLint)lw, (GLint)lh, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
            } else if (fi.is_bc && fi.native_comp) {
                glCompressedTexImage2D(tgt, (GLint)l, fi.internal, (GLsizei)lw, (GLsizei)lh, 0, (GLsizei)level_bytes, lin);
            } else {
                glTexImage2D(tgt, (GLint)l, fi.internal, (GLsizei)lw, (GLsizei)lh, 0, fi.format, fi.type, lin);
            }
        }
    }
    /* the decoded fallback outputs final RGBA values directly: keep swizzle identity */
    if (fi.is_bc && !fi.native_comp) {
        GLint id[4] = {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA};
        set_tex_swizzle(target, id);
    } else {
        set_tex_swizzle(target, fi.swz);
    }
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    (void)tex;
    return 1;
}

static int tex_upload(PmTexture *e, const SceGxmTexture *t)
{
    if (!e->tex) {
        e->target = (t->layout == 3) ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
        glGenTextures(1, &e->tex);
        if (!e->tex) return 0;
    }
    GLint prev_active = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prev_active);
    glActiveTexture(GL_TEXTURE0 + 15);
    glBindTexture(e->target, e->tex);
    int ok = upload_texture_impl(e->tex, e->target, t, 0);
    glActiveTexture((GLenum)prev_active);
    e->dirty = !ok;
    return ok;
}

/* ---- sampler object cache ---------------------------------------------------------------------- */
typedef struct PmSampler {
    u32 key;
    GLuint obj;
} PmSampler;
static PmSampler s_samplers[256];
static int s_nsamplers;

GLuint pm_texture_sampler(const SceGxmTexture *t, u32 eff_mips)
{
    GLint minf, magf;
    ext_check();
    /* without half-float linear filtering an RG16F/RGBA16F texture sampled LINEAR is incomplete
     * (black) on strict drivers: fall back to NEAREST for the half-float texture format */
    const int half_tex = t->format == SCE_GXM_TEXTURE_FORMAT_F16F16_00GR && !s_has_half_linear;
    int has_mips = eff_mips > 1u && !half_tex;
    if (t->min_filter == SCE_GXM_TEXTURE_FILTER_LINEAR) {
        if (!has_mips) minf = GL_LINEAR;
        else if (t->mip_filter == SCE_GXM_TEXTURE_MIP_FILTER_ENABLED) minf = GL_LINEAR_MIPMAP_LINEAR;
        else minf = GL_LINEAR_MIPMAP_NEAREST;
    } else {
        if (!has_mips) minf = GL_NEAREST;
        else if (t->mip_filter == SCE_GXM_TEXTURE_MIP_FILTER_ENABLED) minf = GL_NEAREST_MIPMAP_LINEAR;
        else minf = GL_NEAREST_MIPMAP_NEAREST;
    }
    magf = t->mag_filter == SCE_GXM_TEXTURE_FILTER_LINEAR ? GL_LINEAR : GL_NEAREST;
    if (half_tex) minf = magf = GL_NEAREST;
    GLint wrap_s = t->uaddr == SCE_GXM_TEXTURE_ADDR_CLAMP ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    GLint wrap_t = t->vaddr == SCE_GXM_TEXTURE_ADDR_CLAMP ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    u32 key = (u32)minf ^ ((u32)magf << 8) ^ ((u32)wrap_s << 16) ^ ((u32)wrap_t << 20) ^ ((t->lod_bias & 63u) << 24);
    for (int i = 0; i < s_nsamplers; i++)
        if (s_samplers[i].key == key) return s_samplers[i].obj;
    if (s_nsamplers >= (int)(sizeof s_samplers / sizeof s_samplers[0])) return 0;
    GLuint obj = 0;
    glGenSamplers(1, &obj);
    if (!obj) return 0;
    glSamplerParameteri(obj, GL_TEXTURE_MIN_FILTER, minf);
    glSamplerParameteri(obj, GL_TEXTURE_MAG_FILTER, magf);
    glSamplerParameteri(obj, GL_TEXTURE_WRAP_S, wrap_s);
    glSamplerParameteri(obj, GL_TEXTURE_WRAP_T, wrap_t);
    glSamplerParameteri(obj, GL_TEXTURE_WRAP_R, t->uaddr == SCE_GXM_TEXTURE_ADDR_CLAMP ? GL_CLAMP_TO_EDGE : GL_REPEAT);
    ext_check();
    if (s_has_lod_bias) {
        f32 bias = ((int)t->lod_bias - 31) * 0.125f;
        glSamplerParameterf(obj, GL_TEXTURE_LOD_BIAS, bias);
    }
    s_samplers[s_nsamplers].key = key;
    s_samplers[s_nsamplers].obj = obj;
    s_nsamplers++;
    return obj;
}

/* ---- memory range registry --------------------------------------------------------------------- */
typedef struct PmRange {
    u8 *ptr;
    u32 size;
    int dynamic;
    GLuint buf;
    int uploaded;
} PmRange;
static PmRange *s_ranges;
static u32 s_nranges, s_ranges_cap;
static void idx_cache_free_range(const u8 *a, const u8 *b);

static int range_find_index(const void *ptr)
{
    u32 lo = 0, hi = s_nranges;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if ((const u8 *)ptr < s_ranges[mid].ptr) hi = mid;
        else lo = mid + 1;
    }
    if (!lo) return -1;
    PmRange *r = &s_ranges[lo - 1];
    if ((const u8 *)ptr >= r->ptr && (const u8 *)ptr < r->ptr + r->size) return (int)(lo - 1);
    return -1;
}

static void range_insert(void *ptr, u32 size, int dynamic)
{
    if (!ptr || !size) return;
    u32 lo = 0, hi = s_nranges;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        if (s_ranges[mid].ptr < (u8 *)ptr) lo = mid + 1;
        else hi = mid;
    }
    if (lo < s_nranges && s_ranges[lo].ptr == (u8 *)ptr) {
        if (dynamic) s_ranges[lo].dynamic = 1;
        return;
    }
    if (s_nranges == s_ranges_cap) {
        u32 nc = s_ranges_cap ? s_ranges_cap * 2u : 1024u;
        PmRange *n = (PmRange *)realloc(s_ranges, nc * sizeof *n);
        if (!n) return;
        s_ranges = n;
        s_ranges_cap = nc;
    }
    memmove(&s_ranges[lo + 1], &s_ranges[lo], (s_nranges - lo) * sizeof *s_ranges);
    PmRange *r = &s_ranges[lo];
    memset(r, 0, sizeof *r);
    r->ptr = (u8 *)ptr;
    r->size = size;
    r->dynamic = dynamic;
    s_nranges++;
}

void pm_track_mem(void *ptr, u32 size, int dynamic) { range_insert(ptr, size, dynamic); }

void pm_mark_dynamic(void *ptr, u32 size)
{
    if (!ptr) return;
    if (size) {
        range_insert(ptr, size, 1);
        return;
    }
    int i = range_find_index(ptr);
    if (i >= 0) s_ranges[i].dynamic = 1;
}

void pm_untrack_mem(const void *ptr, u32 size)
{
    (void)size;
    int i = range_find_index(ptr);
    if (i < 0) return;
    if (s_ranges[i].ptr != (const u8 *)ptr) return;
    PmRange r = s_ranges[i];
    if (r.buf) { glDeleteBuffers(1, &r.buf); pm_gl_invalidate(); }
    idx_cache_free_range(r.ptr, r.ptr + r.size);
    if (r.uploaded) pm_memory_freed(r.ptr, r.size);
    memmove(&s_ranges[i], &s_ranges[i + 1], (s_nranges - (u32)i - 1u) * sizeof *s_ranges);
    s_nranges--;
}

/* ---- known swizzled descriptors (for shadow-map RT tile discovery / initial contents) ---------- */
typedef struct DescRec {
    const void *data;
    u32 w, h, mips, fmt;
    u8 layout;
} DescRec;
static DescRec *s_desc;
static u32 s_ndesc, s_desc_cap;

void pm_texture_note_init(const SceGxmTexture *t)
{
    u32 mips = t->mip_count ? t->mip_count : 1u;
    PmTexture *e = tex_find(t->data, t->width, t->height, mips, t->format, (u8)t->layout, 1);
    if (e) e->dirty = 1;
    /* Eager upload for brand-new textures created between passes (the streaming/load path):
     * paying the unswizzle/upload at load time instead of as a hitch on the first draw that
     * binds the texture. Surface-backed descriptors (display/post/shadow) skip it: their GL
     * texture comes from the render surface, not the CPU copy. */
    if (e && !e->tex && pm_gl_ready() && pm_scene_depth() == 0 && !pm_surface_find_for_texture(t))
        tex_upload(e, t);
    if (t->layout == 0 || t->layout == 3) {
        for (u32 i = 0; i < s_ndesc; i++)
            if (s_desc[i].data == t->data && s_desc[i].w == t->width && s_desc[i].h == t->height &&
                s_desc[i].fmt == t->format && s_desc[i].layout == t->layout) {
                s_desc[i].mips = mips;
                return;
            }
        if (s_ndesc == s_desc_cap) {
            u32 nc = s_desc_cap ? s_desc_cap * 2u : 512u;
            DescRec *n = (DescRec *)realloc(s_desc, nc * sizeof *n);
            if (!n) return;
            s_desc = n;
            s_desc_cap = nc;
        }
        DescRec *d = &s_desc[s_ndesc++];
        d->data = t->data; d->w = t->width; d->h = t->height; d->mips = mips; d->fmt = t->format; d->layout = (u8)t->layout;
    }
}

void pm_texture_dirty_range(const void *ptr, u32 size)
{
    if (!ptr || !size) return;
    const u8 *a = (const u8 *)ptr, *b = a + size;
    for (u32 i = 0; i < PM_TEX_BUCKETS; i++)
        for (PmTexture *e = s_tex[i]; e; e = e->next) {
            const u8 *d = (const u8 *)e->data;
            if (d >= a && d < b) e->dirty = 1;
        }
}

void pm_mem_written(const void *ptr, u32 size) { pm_texture_dirty_range(ptr, size); }

/* ---- render-target surfaces -------------------------------------------------------------------- */
struct PmSurface {
    PmSurface *next;
    u8 *base;
    u32 tex_w, tex_h, cs_w;
    u32 fmt; /* SceGxmColorFormat */
    u8 layout; /* 0 swizzled, 1 linear, 2 tiled */
    int int_kind; /* 0 RGBA8, 1 RG16F, 2 RGBA16F, 3 RGBA8 fallback half */
    GLuint tex, fbo, depth_rb;
    GLuint pbo[2];            /* async color readback (display surfaces), harvested next EndScene */
    int pbo_ready_idx;        /* pbo holding a finished frame to copy out, -1 = none */
    int pbo_next;             /* pbo to write this frame */
    u32 pbo_w, pbo_h, pbo_stride;
};
static PmSurface *s_surfaces;

static int surf_fmt_is_half(u32 fmt) { return fmt == SCE_GXM_COLOR_FORMAT_F16F16_GR; }

static GLuint create_color_tex(u32 w, u32 h, u32 fmt, int int_kind)
{
    GLuint tex = 0;
    glGenTextures(1, &tex);
    if (!tex) return 0;
    glBindTexture(GL_TEXTURE_2D, tex);
    GLint id[4] = {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA};
    set_tex_swizzle(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (!surf_fmt_is_half(fmt)) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    } else if (int_kind == 1) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, (GLsizei)w, (GLsizei)h, 0, GL_RG, GL_HALF_FLOAT, NULL);
    } else if (int_kind == 2) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_HALF_FLOAT, NULL);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    }
    return tex;
}

static int attach_and_check(PmSurface *s)
{
    GLint prev_fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    if (!s->fbo) glGenFramebuffers(1, &s->fbo);
    /* depth renderbuffers are created lazily (surface_ensure_depth): color-only targets
     * (post/glow) never pay for a depth attachment they do not use */
    glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->tex, 0);
    if (s->depth_rb) glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, s->depth_rb);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
    return st == GL_FRAMEBUFFER_COMPLETE;
}

static void surface_ensure_depth(PmSurface *s)
{
    if (!s || s->depth_rb) return;
    glGenRenderbuffers(1, &s->depth_rb);
    if (!s->depth_rb) return;
    glBindRenderbuffer(GL_RENDERBUFFER, s->depth_rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, (GLsizei)s->tex_w, (GLsizei)s->tex_h);
    GLint prev_fbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, s->depth_rb);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
}

static void surface_delete(PmSurface *s)
{
    if (s->tex) glDeleteTextures(1, &s->tex);
    if (s->fbo) glDeleteFramebuffers(1, &s->fbo);
    if (s->depth_rb) glDeleteRenderbuffers(1, &s->depth_rb);
    if (s->pbo[0] || s->pbo[1]) glDeleteBuffers(2, s->pbo);
    free(s);
}

/* Drop stale surfaces for the same base+layout (render size changed): without this every
 * resolution switch accumulates another full set of display surfaces for the process life. */
static void surface_drop_same_base(u8 *base, u8 layout)
{
    for (PmSurface **ps = &s_surfaces; *ps;) {
        PmSurface *s = *ps;
        if (s->base == base && s->layout == layout) {
            *ps = s->next;
            surface_delete(s);
        } else {
            ps = &s->next;
        }
    }
}

static PmSurface *surface_create(u8 *base, u32 tex_w, u32 tex_h, u32 cs_w, u32 fmt, u8 layout, const SceGxmTexture *init_desc)
{
    PmSurface *s = (PmSurface *)calloc(1, sizeof *s);
    if (!s) return NULL;
    s->base = base;
    s->tex_w = tex_w;
    s->tex_h = tex_h;
    s->cs_w = cs_w;
    s->fmt = fmt;
    s->layout = layout;
    ext_check();
    if (!surf_fmt_is_half(fmt)) {
        s->int_kind = 0;
    } else if (s_has_half_cb || s_has_float_cb) {
        s->int_kind = 1; /* try RG16F first, RGBA16F if incomplete */
    } else {
        s->int_kind = 3;
    }
    for (int attempt = 0; attempt < 3; attempt++) {
        s->tex = create_color_tex(tex_w, tex_h, fmt, s->int_kind);
        if (!s->tex) break;
        if (attach_and_check(s)) break;
        glDeleteTextures(1, &s->tex);
        s->tex = 0;
        if (s->int_kind == 1) s->int_kind = 2;
        else s->int_kind = 3;
    }
    if (!s->tex) {
        free(s);
        return NULL;
    }
    if (surf_fmt_is_half(fmt) && init_desc && s->int_kind != 1) {
        upload_texture_impl(s->tex, GL_TEXTURE_2D, init_desc, s->int_kind == 2 ? 2 : 3);
    } else if (surf_fmt_is_half(fmt) && init_desc && s->int_kind == 1) {
        /* RG16F: upload raw swizzled/linear RG halfs */
        GLint prev_active = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &prev_active);
        glActiveTexture(GL_TEXTURE15);
        glBindTexture(GL_TEXTURE_2D, s->tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_RED);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_G, GL_GREEN);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_ZERO);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, GL_ZERO);
        upload_texture_impl(s->tex, GL_TEXTURE_2D, init_desc, 1);
        glActiveTexture((GLenum)prev_active);
    }
    s->next = s_surfaces;
    s_surfaces = s;
    return s;
}

static PmSurface *surface_find_exact(const u8 *base, u32 tex_w, u32 tex_h, u32 fmt, u8 layout)
{
    for (PmSurface *s = s_surfaces; s; s = s->next)
        if (s->base == base && s->tex_w == tex_w && s->tex_h == tex_h && s->fmt == fmt && s->layout == layout) return s;
    return NULL;
}

static u32 desc_bytes(const DescRec *d)
{
    FmtInfo fi;
    if (!fmt_info(d->fmt, &fi)) return 0;
    u32 levels = d->mips ? d->mips : 1;
    u32 bytes = fmt_level_offset(&fi, d->w, d->h, levels);
    if (d->layout == 3) bytes = cube_face_stride(&fi, d->w, d->h) * 6u;
    return bytes;
}

static u32 color_fmt_for_texfmt(u32 texfmt)
{
    if (texfmt == SCE_GXM_TEXTURE_FORMAT_F16F16_00GR) return SCE_GXM_COLOR_FORMAT_F16F16_GR;
    if (texfmt == SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR || texfmt == SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1BGR)
        return SCE_GXM_COLOR_FORMAT_A8B8G8R8;
    return 0xFFFFFFFFu;
}

static int texfmt_matches_surface(u32 texfmt, u32 surf_fmt)
{
    return color_fmt_for_texfmt(texfmt) == surf_fmt;
}

PmSurface *pm_surface_for_color(const SceGxmColorSurface *cs, const SceGxmRenderTarget *rt)
{
    (void)rt;
    if (!cs || !cs->data) return NULL;
    u8 *data = (u8 *)cs->data;
    if (cs->type == SCE_GXM_COLOR_SURFACE_LINEAR) {
        u32 tw = cs->stride ? cs->stride : cs->width;
        PmSurface *s = surface_find_exact(data, tw, cs->height, (u32)cs->format, 1);
        if (s) return s;
        surface_drop_same_base(data, 1);
        return surface_create(data, tw, cs->height, cs->width, (u32)cs->format, 1, NULL);
    }
    if (cs->type == SCE_GXM_COLOR_SURFACE_TILED) {
        PmSurface *s = surface_find_exact(data, cs->width, cs->height, (u32)cs->format, 2);
        if (s) return s;
        surface_drop_same_base(data, 2);
        return surface_create(data, cs->width, cs->height, cs->width, (u32)cs->format, 2, NULL);
    }
    /* swizzled: full surface or a tile inside an existing (or known) full texture */
    for (PmSurface *s = s_surfaces; s; s = s->next) {
        if (s->layout != 0 || s->fmt != (u32)cs->format) continue;
        size_t full_bytes = (size_t)s->tex_w * s->tex_h * 4u;
        if (data >= s->base && data < s->base + full_bytes) return s;
    }
    for (u32 i = 0; i < s_ndesc; i++) {
        const DescRec *d = &s_desc[i];
        if (d->layout != 0) continue;
        u32 cf = color_fmt_for_texfmt(d->fmt);
        if (cf != (u32)cs->format) continue;
        u32 bytes = desc_bytes(d);
        if (!bytes) continue;
        if (data >= (const u8 *)d->data && data < (const u8 *)d->data + bytes) {
            SceGxmTexture tmp;
            memset(&tmp, 0, sizeof tmp);
            tmp.data = d->data;
            tmp.width = d->w;
            tmp.height = d->h;
            tmp.mip_count = d->mips;
            tmp.format = d->fmt;
            tmp.layout = d->layout;
            PmSurface *s = surface_create((u8 *)d->data, d->w, d->h, d->w, cf, 0, &tmp);
            if (s) return s;
        }
    }
    /* unknown full swizzled surface */
    PmSurface *s = surface_find_exact(data, cs->width, cs->height, (u32)cs->format, 0);
    if (s) return s;
    return surface_create(data, cs->width, cs->height, cs->width, (u32)cs->format, 0, NULL);
}

PmSurface *pm_surface_find_for_texture(const SceGxmTexture *t)
{
    if (!t || !t->data) return NULL;
    const u8 layout = (t->layout == 3) ? 0 : (u8)t->layout;
    for (PmSurface *s = s_surfaces; s; s = s->next) {
        if (s->base != (const u8 *)t->data) continue;
        if (s->layout != layout) continue;
        if (!texfmt_matches_surface(t->format, s->fmt)) continue;
        if (t->height != s->tex_h) continue;
        if (t->width != s->tex_w && t->width != s->cs_w) continue;
        return s;
    }
    return NULL;
}

u32 pm_surface_tex_w(PmSurface *s) { return s ? s->tex_w : 0; }
u32 pm_surface_tex_h(PmSurface *s) { return s ? s->tex_h : 0; }
GLuint pm_surface_texture(PmSurface *s) { return s ? s->tex : 0; }
GLuint pm_surface_fbo(PmSurface *s) { return s ? s->fbo : 0; }

void pm_surface_begin_scene(PmSurface *s, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds, int *origin_x, int *origin_y,
                            int *surf_w, int *surf_h)
{
    if (ds) surface_ensure_depth(s);
    int ox = 0, oy = 0, sw = cs->width, sh = cs->height;
    if (cs->type == SCE_GXM_COLOR_SURFACE_SWIZZLED && s && (const u8 *)cs->data != s->base) {
        /* a tile surface inside a known full swizzled texture: its first element sits at the
         * Morton index of the tile origin (gfx_tl_swizzle_index), 4 bytes per color element */
        size_t off = (size_t)((const u8 *)cs->data - s->base);
        u32 grid_x = cs->width ? s->tex_w / cs->width : 0;
        u32 grid_y = cs->height ? s->tex_h / cs->height : 0;
        int found = 0;
        if (grid_x > 0 && grid_x <= 64 && grid_y > 0 && grid_y <= 64) {
            for (u32 ty = 0; ty < grid_y && !found; ty++)
                for (u32 tx = 0; tx < grid_x && !found; tx++) {
                    size_t want = (size_t)gfx_tl_swizzle_index(tx * cs->width, ty * cs->height, s->tex_w, s->tex_h) * 4u;
                    if (want == off) {
                        ox = (int)(tx * cs->width);
                        oy = (int)(ty * cs->height);
                        found = 1;
                    }
                }
        }
        sw = cs->width;
        sh = cs->height;
    } else if (cs->type == SCE_GXM_COLOR_SURFACE_SWIZZLED && s && (const u8 *)cs->data == s->base) {
        sw = cs->width;
        sh = cs->height;
    }
    if (origin_x) *origin_x = ox;
    if (origin_y) *origin_y = oy;
    if (surf_w) *surf_w = sw;
    if (surf_h) *surf_h = sh;
}

void pm_surface_readback_color(PmSurface *s, const SceGxmColorSurface *cs)
{
    if (!s || !cs || !cs->data || cs->format != SCE_GXM_COLOR_FORMAT_A8B8G8R8) return;
    const u32 bytes = cs->stride * cs->height * 4u;
    if (!s->pbo[0] && !s->pbo[1]) {
        s->pbo_ready_idx = -1;
        glGenBuffers(2, s->pbo);
    }
    if (s->pbo[0] && s->pbo[1]) {
        /* Harvest last frame's pixels first (the GPU has had a frame to finish them, so this
         * map does not stall the pipeline the way a synchronous readback at EndScene does --
         * on tile-based GPUs that readback also forces an early tile flush every frame).
         * The CPU consumers (eye-adaptation luma, backdrop) tolerate one frame of latency. */
        if (s->pbo_ready_idx >= 0) {
            glBindBuffer(GL_PIXEL_PACK_BUFFER, s->pbo[s->pbo_ready_idx]);
            void *m = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)s->pbo_stride * s->pbo_h * 4u, GL_MAP_READ_BIT);
            if (m) {
                if (s->pbo_stride == cs->stride && s->pbo_w == cs->width && s->pbo_h == cs->height) {
                    memcpy(cs->data, m, bytes);
                } else {
                    u32 rows = s->pbo_h < cs->height ? s->pbo_h : cs->height;
                    u32 cols = s->pbo_w < cs->width ? s->pbo_w : cs->width;
                    for (u32 y = 0; y < rows; y++)
                        memcpy((u8 *)cs->data + (size_t)y * cs->stride * 4u, (const u8 *)m + (size_t)y * s->pbo_stride * 4u, (size_t)cols * 4u);
                }
            }
            glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
            s->pbo_ready_idx = -1;
        }
        const int cur = s->pbo_next;
        glBindBuffer(GL_PIXEL_PACK_BUFFER, s->pbo[cur]);
        glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)bytes, NULL, GL_STREAM_READ);
        glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glPixelStorei(GL_PACK_ROW_LENGTH, (GLint)cs->stride);
        glReadPixels(0, 0, (GLsizei)cs->width, (GLsizei)cs->height, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        s->pbo_ready_idx = cur;
        s->pbo_next ^= 1;
        s->pbo_w = cs->width;
        s->pbo_h = cs->height;
        s->pbo_stride = cs->stride;
        pm_mem_written(cs->data, bytes);
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, (GLint)cs->stride);
    glReadPixels(0, 0, (GLsizei)cs->width, (GLsizei)cs->height, GL_RGBA, GL_UNSIGNED_BYTE, cs->data);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    pm_mem_written(cs->data, bytes);
}

void pm_surface_readback_depth(PmSurface *s, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds)
{
    if (!s || !cs || !ds || !ds->depth_data) return;
    const u32 w = cs->width, h = cs->height;
    if (!w || !h) return;
    u16 *tmp = (u16 *)malloc((size_t)w * h * sizeof *tmp);
    if (!tmp) return;
    glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 2);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glReadPixels(0, 0, (GLsizei)w, (GLsizei)h, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, tmp);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    u32 *dst = (u32 *)ds->depth_data;
    const u32 tw = (w + 31u) / 32u;
    for (u32 y = 0; y < h; y++) {
        for (u32 x = 0; x < w; x++) {
            u32 v = tmp[(size_t)y * w + x];
            u32 v24 = (v << 8) | (v >> 8);
            dst[((size_t)(y >> 5) * tw + (x >> 5)) * 1024u + (y & 31u) * 32u + (x & 31u)] = v24;
        }
    }
    pm_mem_written(ds->depth_data, (size_t)tw * ((h + 31u) / 32u) * 1024u * 4u);
    free(tmp);
}

/* Tell the driver this surface's depth will not be preserved (tile-based GPUs then avoid
 * writing depth tiles back to DRAM at the pass boundary). Only called after any force_store
 * readback, for surfaces whose depth the engine clears again next use. */
typedef void (*PmDiscardFn)(GLenum target, GLsizei numAttachments, const GLenum *attachments);
static PmDiscardFn s_discard_fn;
static int s_discard_tried;

void pm_surface_discard_depth(PmSurface *s)
{
    if (!s || !s->fbo) return;
    ext_check();
    if (!s_has_discard) return;
    if (!s_discard_tried) {
        s_discard_tried = 1;
        s_discard_fn = (PmDiscardFn)(void *)dlsym(RTLD_DEFAULT, "glDiscardFramebufferEXT");
    }
    if (!s_discard_fn) return;
    glBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
    const GLenum att = GL_DEPTH_STENCIL_ATTACHMENT;
    s_discard_fn(GL_FRAMEBUFFER, 1, &att);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    pm_gl_invalidate();
}

/* ---- public texture resolve -------------------------------------------------------------------- */
GLuint pm_texture_resolve(const SceGxmTexture *t, GLenum *target_out, int *is_cube_out)
{
    if (!t || !t->data) return 0;
    ext_check();
    PmSurface *s = pm_surface_find_for_texture(t);
    if (s) {
        if (target_out) *target_out = GL_TEXTURE_2D;
        if (is_cube_out) *is_cube_out = 0;
        return s->tex;
    }
    u32 mips = t->mip_count ? t->mip_count : 1u;
    u8 layout = (u8)t->layout;
    PmTexture *e = tex_find(t->data, t->width, t->height, mips, t->format, layout, 1);
    if (!e) return 0;
    if (e->dirty || !e->tex) {
        if (!tex_upload(e, t)) return e->tex;
    }
    if (target_out) *target_out = e->target;
    if (is_cube_out) *is_cube_out = (layout == 3);
    return e->tex;
}


/* ---- scan cache for static index buffers ------------------------------------------------------- */
typedef struct PmIdxCache {
    struct PmIdxCache *next;
    const void *ptr;
    u32 count, max_index;
    u8 is32;
} PmIdxCache;
#define PM_IDX_BUCKETS 1024u
static PmIdxCache *s_idx_cache[PM_IDX_BUCKETS];

static int ptr_is_static(const void *ptr, u32 need)
{
    int ri = range_find_index(ptr);
    if (ri < 0) return 0;
    PmRange *r = &s_ranges[ri];
    if (r->dynamic) return 0;
    return (const u8 *)ptr + need <= r->ptr + r->size;
}

static void idx_cache_free_range(const u8 *a, const u8 *b)
{
    for (u32 i = 0; i < PM_IDX_BUCKETS; i++) {
        PmIdxCache **pp = &s_idx_cache[i];
        while (*pp) {
            PmIdxCache *e = *pp;
            const u8 *p = (const u8 *)e->ptr;
            if (p >= a && p < b) {
                *pp = e->next;
                free(e);
            } else {
                pp = &e->next;
            }
        }
    }
}

u32 pm_index_max(const void *ptr, u32 count, int is32)
{
    const u32 isize = is32 ? 4u : 2u;
    if (!ptr || !count) return 0;
    const int cache = ptr_is_static(ptr, count * isize);
    if (cache) {
        u64 hsh = (((u64)(uintptr_t)ptr >> 4) * 0x9E3779B97F4A7C15ull) ^ ((u64)count << 1) ^ (u64)is32;
        hsh ^= hsh >> 32;
        u32 b = (u32)hsh & (PM_IDX_BUCKETS - 1u);
        for (PmIdxCache *e = s_idx_cache[b]; e; e = e->next)
            if (e->ptr == ptr && e->count == count && e->is32 == (u8)is32) return e->max_index;
        u32 mx = 0;
        if (is32) {
            const u32 *ix = (const u32 *)ptr;
            for (u32 i = 0; i < count; i++) if (ix[i] > mx) mx = ix[i];
        } else {
            const u16 *ix = (const u16 *)ptr;
            for (u32 i = 0; i < count; i++) if (ix[i] > mx) mx = ix[i];
        }
        PmIdxCache *e = (PmIdxCache *)malloc(sizeof *e);
        if (e) {
            e->ptr = ptr; e->count = count; e->max_index = mx; e->is32 = (u8)is32;
            e->next = s_idx_cache[b];
            s_idx_cache[b] = e;
        }
        return mx;
    }
    u32 mx = 0;
    if (is32) {
        const u32 *ix = (const u32 *)ptr;
        for (u32 i = 0; i < count; i++) if (ix[i] > mx) mx = ix[i];
    } else {
        const u16 *ix = (const u16 *)ptr;
        for (u32 i = 0; i < count; i++) if (ix[i] > mx) mx = ix[i];
    }
    return mx;
}

/* ---- stream / static buffer resolution --------------------------------------------------------- */
typedef struct PmStream {
    GLuint buf;
    GLsizei cap;
    GLintptr used;
} PmStream;
static PmStream s_stream[2]; /* 0 vertex, 1 index */

static GLuint stream_upload(int kind, const void *ptr, u32 bytes, GLintptr *out_off)
{
    PmStream *st = &s_stream[kind];
    if (!st->buf) {
        st->cap = kind == 0 ? (8 << 20) : (4 << 20);
        glGenBuffers(1, &st->buf);
        if (!st->buf) return 0;
        glBindBuffer(GL_ARRAY_BUFFER, st->buf);
        glBufferData(GL_ARRAY_BUFFER, st->cap, NULL, GL_STREAM_DRAW);
        st->used = 0;
    }
    GLintptr off = (st->used + 15) & ~(GLintptr)15;
    if (off + bytes > (GLintptr)st->cap) {
        GLsizei nc = st->cap ? st->cap : (1 << 20);
        while ((GLsizei)(off + bytes) > nc) nc *= 2;
        glBindBuffer(GL_ARRAY_BUFFER, st->buf);
        glBufferData(GL_ARRAY_BUFFER, nc, NULL, GL_STREAM_DRAW);
        st->cap = nc;
        off = 0;
    }
    glBindBuffer(GL_ARRAY_BUFFER, st->buf);
    glBufferSubData(GL_ARRAY_BUFFER, off, (GLsizeiptr)bytes, ptr);
    st->used = off + bytes;
    *out_off = off;
    return st->buf;
}

PmBufferRef pm_buffer_resolve(const void *ptr, u32 need_bytes, int is_index)
{
    PmBufferRef out = {0, 0};
    if (!ptr || !need_bytes) return out;
    int ri = range_find_index(ptr);
    if (ri >= 0) {
        PmRange *r = &s_ranges[ri];
        if (!r->dynamic && (const u8 *)ptr + need_bytes <= r->ptr + r->size) {
            if (!r->buf) {
                ext_check();
                glGenBuffers(1, &r->buf);
                if (!r->buf) return out;
                glBindBuffer(GL_ARRAY_BUFFER, r->buf);
                glBufferData(GL_ARRAY_BUFFER, r->size, r->ptr, GL_STATIC_DRAW);
                r->uploaded = 1;
            }
            out.buf = r->buf;
            out.offset = (uintptr_t)((const u8 *)ptr - r->ptr);
            return out;
        }
    }
    GLintptr off = 0;
    GLuint buf = stream_upload(is_index ? 1 : 0, ptr, need_bytes, &off);
    out.buf = buf;
    out.offset = (uintptr_t)off;
    return out;
}

void pm_begin_frame(void)
{
    pm_compile_pump(2); /* a couple of async shader compiles between passes, never mid-scene */
    /* orphan the per-frame stream buffers so the previous frame's GPU work is not waited on */
    for (int k = 0; k < 2; k++) {
        if (!s_stream[k].buf) continue;
        glBindBuffer(GL_ARRAY_BUFFER, s_stream[k].buf);
        glBufferData(GL_ARRAY_BUFFER, s_stream[k].cap, NULL, GL_STREAM_DRAW);
        s_stream[k].used = 0;
    }
}

/* ---- memory freed ------------------------------------------------------------------------------ */
void pm_memory_freed(const void *ptr, u32 size)
{
    if (!ptr || !size) return;
    const u8 *a = (const u8 *)ptr, *b = a + size;
    idx_cache_free_range(a, b);
    for (u32 i = 0; i < PM_TEX_BUCKETS; i++) {
        PmTexture **pp = &s_tex[i];
        while (*pp) {
            PmTexture *e = *pp;
            const u8 *d = (const u8 *)e->data;
            if (d >= a && d < b) {
                if (e->tex) glDeleteTextures(1, &e->tex);
                *pp = e->next;
                free(e);
            } else {
                pp = &e->next;
            }
        }
    }
    for (PmSurface **ps = &s_surfaces; *ps;) {
        PmSurface *s = *ps;
        if (s->base >= a && s->base < b) {
            if (s->tex) glDeleteTextures(1, &s->tex);
            if (s->fbo) glDeleteFramebuffers(1, &s->fbo);
            if (s->depth_rb) glDeleteRenderbuffers(1, &s->depth_rb);
            if (s->pbo[0] || s->pbo[1]) glDeleteBuffers(2, s->pbo);
            *ps = s->next;
            free(s);
        } else {
            ps = &s->next;
        }
    }
    for (u32 i = 0; i < s_ndesc;) {
        const u8 *d = (const u8 *)s_desc[i].data;
        if (d >= a && d < b) s_desc[i] = s_desc[--s_ndesc];
        else i++;
    }
}

/* ---- present ----------------------------------------------------------------------------------- */
static struct {
    int init, failed;
    GLuint prog, vao, vbo, sampler, fallback_tex;
    GLint loc_uvmax, loc_off, loc_scale;
} s_pres;

static const char *k_pres_vs =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location=0) in vec2 aPos;\n"
    "layout(location=1) in vec2 aUV;\n"
    "uniform vec2 uOff;\n"
    "uniform vec2 uScale;\n"
    "out vec2 vUV;\n"
    "void main(){ gl_Position = vec4(uOff + aPos * uScale, 0.0, 1.0); vUV = aUV; }\n";

static const char *k_pres_fs =
    "#version 300 es\n"
    "precision highp float;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec2 uUVMax;\n"
    "in vec2 vUV;\n"
    "out vec4 o;\n"
    "void main(){ vec2 uv = vUV * vec2(uUVMax.x, 1.0); o = vec4(texture(uTex, uv).rgb, 1.0); }\n";

static GLuint compile_simple(GLenum type, const char *src)
{
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static void present_init(void)
{
    if (s_pres.init) return;
    s_pres.init = 1;
    GLuint vs = compile_simple(GL_VERTEX_SHADER, k_pres_vs);
    GLuint fs = compile_simple(GL_FRAGMENT_SHADER, k_pres_fs);
    if (!vs || !fs) {
        s_pres.failed = 1;
        return;
    }
    s_pres.prog = glCreateProgram();
    glAttachShader(s_pres.prog, vs);
    glAttachShader(s_pres.prog, fs);
    glLinkProgram(s_pres.prog);
    GLint ok = 0;
    glGetProgramiv(s_pres.prog, GL_LINK_STATUS, &ok);
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (!ok) {
        s_pres.failed = 1;
        return;
    }
    s_pres.loc_off = glGetUniformLocation(s_pres.prog, "uOff");
    s_pres.loc_scale = glGetUniformLocation(s_pres.prog, "uScale");
    s_pres.loc_uvmax = glGetUniformLocation(s_pres.prog, "uUVMax");
    static const float quad[] = {
        -1.f, 1.f, 0.f, 0.f,
        -1.f, -1.f, 0.f, 1.f,
        1.f, 1.f, 1.f, 0.f,
        1.f, -1.f, 1.f, 1.f,
    };
    glGenVertexArrays(1, &s_pres.vao);
    glBindVertexArray(s_pres.vao);
    glGenBuffers(1, &s_pres.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, s_pres.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)(2 * sizeof(float)));
    glBindVertexArray(0);
    glGenSamplers(1, &s_pres.sampler);
    glSamplerParameteri(s_pres.sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glSamplerParameteri(s_pres.sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameteri(s_pres.sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(s_pres.sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

void pm_present_surface(const void *address, int w, int h, int pitch_pixels, int has_alpha)
{
    (void)has_alpha;
    present_init();
    if (s_pres.failed || w <= 0 || h <= 0) return;
    int dw = 0, dh = 0;
    osk_pm_video_drawable(&dw, &dh);
    if (dw <= 0 || dh <= 0) return;
    /* which GL texture holds the picture? */
    GLuint tex = 0;
    float umax = 1.f;
    PmSurface *surf = NULL;
    for (PmSurface *s = s_surfaces; s; s = s->next) {
        if (s->base == (const u8 *)address && s->layout == 1 && !surf_fmt_is_half(s->fmt)) { surf = s; break; }
    }
    if (surf) {
        tex = surf->tex;
        umax = surf->tex_w ? (float)w / (float)surf->tex_w : 1.f;
        if (umax > 1.f) umax = 1.f;
    } else if (address) {
        if (!s_pres.fallback_tex) glGenTextures(1, &s_pres.fallback_tex);
        tex = s_pres.fallback_tex;
        GLint prev_active = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &prev_active);
        glActiveTexture(GL_TEXTURE15);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        GLint swz[4] = {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA};
        set_tex_swizzle(GL_TEXTURE_2D, swz);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, pitch_pixels > 0 ? pitch_pixels : w);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, address);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glActiveTexture((GLenum)prev_active);
    }
    if (!tex) return;

    /* compute the aspect-preserving destination rectangle */
    float target_aspect = (float)w / (float)h;
    int mode = osk_pm_display_aspect_mode();
    float win_aspect = (float)dw / (float)dh;
    if (mode == 1) {
        f32 a = osk_pm_display_aspect();
        if (a > 0.1f) target_aspect = a;
    } else if (mode == 2) {
        target_aspect = win_aspect;
    }
    int vx = 0, vy = 0, vw = dw, vh = dh;
    if (mode != 2) {
        if (target_aspect > win_aspect) {
            vh = dh;
            vw = (int)((float)dh * target_aspect + 0.5f);
            if (vw > dw) vw = dw;
            vx = (dw - vw) / 2;
        } else {
            vw = dw;
            vh = (int)((float)dw / target_aspect + 0.5f);
            if (vh > dh) vh = dh;
            vy = (dh - vh) / 2;
        }
    }
    if (surf && vx == 0 && vy == 0 && vw == dw && vh == dh) {
        /* full-window present: a driver blit (hardware scaler/AFBC-friendly) beats a textured
         * quad; the inverted source rect reproduces the shader path's vertical flip */
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, surf->fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glBlitFramebuffer(0, h, w, 0, 0, 0, dw, dh, GL_COLOR_BUFFER_BIT, (w == dw && h == dh) ? GL_NEAREST : GL_LINEAR);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        osk_pm_video_swap();
        pm_gl_invalidate();
        return;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, dw, dh);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    /* clear only the letterbox bands (on tile-based GPUs a full-window clear is a full extra
     * write of the scanout surface every frame); nothing to clear when the picture fills it */
    if (vx > 0) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, vx, dh);
        glClear(GL_COLOR_BUFFER_BIT);
        glScissor(vx + vw, 0, dw - vx - vw, dh);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
    } else if (vy > 0) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, dw, vy);
        glClear(GL_COLOR_BUFFER_BIT);
        glScissor(0, vy + vh, dw, dh - vy - vh);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
    }
    glViewport(vx, vy, vw, vh);
    glUseProgram(s_pres.prog);
    glBindVertexArray(s_pres.vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glBindSampler(0, s_pres.sampler);
    glUniform2f(s_pres.loc_off, 0.f, 0.f);
    glUniform2f(s_pres.loc_scale, 1.f, 1.f);
    glUniform2f(s_pres.loc_uvmax, umax, 1.f);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindSampler(0, 0);
    glBindVertexArray(0);
    glUseProgram(0);
    osk_pm_video_swap();
    pm_gl_invalidate();
}

/* ---- shutdown ---------------------------------------------------------------------------------- */
void pm_gl_shutdown(void)
{
    for (u32 i = 0; i < PM_IDX_BUCKETS; i++) {
        PmIdxCache *e = s_idx_cache[i];
        while (e) { PmIdxCache *n = e->next; free(e); e = n; }
        s_idx_cache[i] = NULL;
    }
    for (u32 i = 0; i < PM_TEX_BUCKETS; i++) {
        PmTexture *e = s_tex[i];
        while (e) {
            PmTexture *n = e->next;
            if (e->tex) glDeleteTextures(1, &e->tex);
            free(e);
            e = n;
        }
        s_tex[i] = NULL;
    }
    while (s_surfaces) {
        PmSurface *s = s_surfaces;
        s_surfaces = s->next;
        if (s->tex) glDeleteTextures(1, &s->tex);
        if (s->fbo) glDeleteFramebuffers(1, &s->fbo);
        if (s->depth_rb) glDeleteRenderbuffers(1, &s->depth_rb);
        if (s->pbo[0] || s->pbo[1]) glDeleteBuffers(2, s->pbo);
        free(s);
    }
    for (int i = 0; i < s_nsamplers; i++)
        if (s_samplers[i].obj) glDeleteSamplers(1, &s_samplers[i].obj);
    s_nsamplers = 0;
    for (int k = 0; k < 2; k++) {
        if (s_stream[k].buf) glDeleteBuffers(1, &s_stream[k].buf);
        memset(&s_stream[k], 0, sizeof s_stream[k]);
    }
    for (u32 i = 0; i < s_nranges; i++)
        if (s_ranges[i].buf) glDeleteBuffers(1, &s_ranges[i].buf);
    free(s_ranges);
    s_ranges = NULL;
    s_nranges = s_ranges_cap = 0;
    free(s_desc);
    s_desc = NULL;
    s_ndesc = s_desc_cap = 0;
    free(s_scratch);
    s_scratch = NULL;
    s_scratch_cap = 0;
    free(s_scratch2);
    s_scratch2 = NULL;
    s_scratch2_cap = 0;
    if (s_pres.prog) glDeleteProgram(s_pres.prog);
    if (s_pres.vao) glDeleteVertexArrays(1, &s_pres.vao);
    if (s_pres.vbo) glDeleteBuffers(1, &s_pres.vbo);
    if (s_pres.sampler) glDeleteSamplers(1, &s_pres.sampler);
    if (s_pres.fallback_tex) glDeleteTextures(1, &s_pres.fallback_tex);
    memset(&s_pres, 0, sizeof s_pres);
}
