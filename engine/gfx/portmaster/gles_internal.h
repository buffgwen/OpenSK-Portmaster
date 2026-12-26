/* Shared state of the PortMaster OpenGL ES 3 compatibility shim for the Vita SceGxm renderer. */
#ifndef OSK_GLES_INTERNAL_H
#define OSK_GLES_INTERNAL_H

#include <GLES3/gl3.h>
#include <osk/types.h>
#include <psp2/gxm.h>
#include "shaders/embed_shaders.h"

#include "gfx/gfx_texlayout.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- logging ---------------------------------------------------------------------------------- */
void pm_log_impl(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#define PM_LOGI(...) pm_log_impl(__VA_ARGS__)
#define PM_LOGE(...) pm_log_impl(__VA_ARGS__)

/* ---- program table / GLSL programs (gles_shaders.c) ------------------------------------------- */

enum { PM_MAX_PARAMS = 48 };

struct SceGxmProgramParameter {
    const char *name;
    u8 category, type;
    u8 comps, buffer, cube, attr_index;
    u16 array, resource;
    u32 rows;
};

struct SceGxmProgram {
    char magic[4];
    u32 bytes;
    const char *name;
    const char *glsl;
    u8 fragment, discard;
    u16 default_words;
    u32 nparams;
    SceGxmProgramParameter param[PM_MAX_PARAMS];
    u32 uses_ub_mask; /* bit 0 / 1: OskFrameBlock / OskMatBlock declared */
    GLuint gl_shader[2];      /* [0] lax (mediump fragment/varyings), [1] strict (all highp) */
    u8 compile_failed[2];
    u8 _pad[2];
};

/* parsed table / GLSL lookup (called lazily by osk_shader_blob) */
void pm_shaders_init(void);
const char *pm_program_glsl(const char *name);

/* lazy GL compilation and linking of (vertex, fragment) pairs */
typedef struct PmLinkedProgram {
    const SceGxmProgram *vs, *fs;
    GLuint gl_prog;
    GLint vdef_loc[PM_MAX_PARAMS];
    GLint fdef_loc[PM_MAX_PARAMS];
    u8 failed;
    u8 strict; /* 1: linked from the strict (all-highp) sources */
} PmLinkedProgram;
PmLinkedProgram *pm_link_program(const SceGxmProgram *vs, const SceGxmProgram *fs);
GLuint pm_shader_stage(const SceGxmProgram *p, int strict);
/* Compile every lax stage up front (startup), reporting progress(done,total) per stage. */
void pm_precompile_stages(void (*progress)(int done, int total, void *user), void *user);
void pm_prelink_pairs(void (*progress)(int done, int total, void *user), void *user);
/* Compile up to `budget` queued stages (called once per frame from pm_begin_frame). */
void pm_compile_pump(int budget);
/* True when a program-binary cache for this exact GPU/driver exists (conf/shadercache). */
int pm_shader_cache_present(void);

/* half float conversion for f16 default uniforms */
f32 pm_half_to_float(u16 h);

/* ---- dynamic state helpers (gles_gxm.c) ------------------------------------------------------- */
typedef struct PmBufferRef {
    GLuint buf;
    uintptr_t offset;
} PmBufferRef;

/* ---- texture/document registry hooks (gles_texture.c) ----------------------------------------- */
void pm_texture_note_init(const SceGxmTexture *t);
int pm_gl_ready(void);    /* sceGxmInitialize ran (a GL context is expected to be current) */
int pm_scene_depth(void); /* open scenes on the (single) context; 0 = between passes */
void pm_texture_dirty_range(const void *ptr, u32 size);
void pm_memory_freed(const void *ptr, u32 size);
void pm_track_mem(void *ptr, u32 size, int dynamic);
void pm_untrack_mem(const void *ptr, u32 size);
void pm_mark_dynamic(void *ptr, u32 size);
void pm_mem_written(const void *ptr, u32 size);
u32 pm_index_max(const void *ptr, u32 count, int is32);

/* resolve a SceGxm descriptor to a GL texture (uploading if needed). Returns 0 on failure. */
GLuint pm_texture_resolve(const SceGxmTexture *t, GLenum *target_out, int *is_cube_out);
GLuint pm_texture_sampler(const SceGxmTexture *t, u32 eff_mips);

/* stream/static vertex/index buffer resolution */
PmBufferRef pm_buffer_resolve(const void *ptr, u32 need_bytes, int is_index);

/* render target surface helpers */
typedef struct PmSurface PmSurface;
PmSurface *pm_surface_for_color(const SceGxmColorSurface *cs, const SceGxmRenderTarget *rt);
PmSurface *pm_surface_find_for_texture(const SceGxmTexture *t);
void pm_surface_begin_scene(PmSurface *s, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds,
                            int *origin_x, int *origin_y, int *surf_w, int *surf_h);
void pm_surface_end_scene(PmSurface *s, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds, int has_sync);
void pm_surface_discard_depth(PmSurface *s);
void pm_surface_readback_color(PmSurface *s, const SceGxmColorSurface *cs);
void pm_surface_readback_depth(PmSurface *s, const SceGxmColorSurface *cs, const SceGxmDepthStencilSurface *ds);
GLuint pm_surface_texture(PmSurface *s);
GLuint pm_surface_fbo(PmSurface *s);
u32 pm_surface_tex_w(PmSurface *s);
u32 pm_surface_tex_h(PmSurface *s);

/* global GL reset on frame boundaries / present */
void pm_gl_invalidate(void);
void pm_gl_shutdown(void);
void pm_begin_frame(void);

/* present to the SDL window */
void pm_present_surface(const void *address, int w, int h, int pitch_pixels, int has_alpha);

/* ---- context/scene implementation details (gles_gxm.c) ---------------------------------------- */
struct SceGxmRenderTarget {
    u16 width, height, scenes;
    u32 id;
};
struct SceGxmSyncObject {
    u32 id;
    int live;
};
struct SceGxmRegisteredProgram {
    const SceGxmProgram *gxp;
    u32 refs;
    int live;
};
struct SceGxmShaderPatcher {
    int live;
};
struct SceGxmVertexProgram {
    const SceGxmProgram *gxp;
    u32 nattr, nstream;
    SceGxmVertexAttribute attr[SCE_GXM_MAX_VERTEX_ATTRIBUTES];
    SceGxmVertexStream stream[4];
    u8 stream_inst_mask;
    u8 stream_used_mask;
};
struct SceGxmFragmentProgram {
    const SceGxmProgram *gxp;
    SceGxmOutputRegisterFormat out_fmt;
    SceGxmBlendInfo blend;
    int has_blend;
    const SceGxmProgram *vertex_gxp;
};

#define PM_DEFAULT_MAX 4096

typedef struct PmStencilState {
    u8 func, sfail, zfail, pass;
    u8 read, write, ref;
} PmStencilState;

typedef struct PmContext {
    int in_scene;
    const SceGxmRenderTarget *rt;
    PmSurface *surface;
    int has_color, has_depth;
    int has_sync;
    int origin_x, origin_y;
    int surf_w, surf_h;
    int full_w, full_h;
    SceGxmColorSurface cs;
    SceGxmDepthStencilSurface ds;

    const SceGxmVertexProgram *vp;
    const SceGxmFragmentProgram *fp;
    const void *streams[4];
    const void *ubuf[2][SCE_GXM_MAX_UNIFORM_BUFFERS];
    u8 ubuf_dirty[2][SCE_GXM_MAX_UNIFORM_BUFFERS];
    const SceGxmTexture *vtex[SCE_GXM_MAX_TEXTURE_UNITS];
    const SceGxmTexture *ftex[SCE_GXM_MAX_TEXTURE_UNITS];
    SceGxmTexture vtex_copy[SCE_GXM_MAX_TEXTURE_UNITS];
    SceGxmTexture ftex_copy[SCE_GXM_MAX_TEXTURE_UNITS];
    u8 vtex_set[SCE_GXM_MAX_TEXTURE_UNITS];
    u8 ftex_set[SCE_GXM_MAX_TEXTURE_UNITS];

    u8 *def[2];
    u8 def_buf[2][PM_DEFAULT_MAX];

    /* GXM state */
    u8 depth_func, back_depth_func;
    u8 depth_write, back_depth_write;
    u8 front_frag, back_frag;
    u8 two_sided;
    u8 cull;
    u8 clip_mode;
    u32 clip[4];
    float vp_off[3], vp_scale[3];
    int depth_bias_factor, depth_bias_units;
    PmStencilState stencil, back_stencil;
    GLuint vao;
} PmContext;

struct SceGxmContext {
    PmContext c;
};

/* GL objects shared by the shim */
GLuint pm_gl_ubo(u32 idx);

#ifdef __cplusplus
}
#endif

#endif
