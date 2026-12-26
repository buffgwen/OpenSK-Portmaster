/* PortMaster OpenGL ES 3 implementation of the SceGxm surface the OpenSK renderer uses. */
#define _GNU_SOURCE 1
#include "gles_internal.h"
#include "gfx/vita/gfx_internal.h"
#include "platform/portmaster.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <malloc.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>

#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include "platform/platform.h"

#ifndef SCE_GXM_ERROR_NOT_WITHIN_SCENE
#define SCE_GXM_ERROR_NOT_WITHIN_SCENE (-1)
#define SCE_GXM_ERROR_WITHIN_SCENE (-2)
#define SCE_GXM_ERROR_INVALID_INDEX_COUNT (-3)
#endif

/* ---- logging ----------------------------------------------------------------------------------- */
void pm_log_impl(const char *fmt, ...)
{
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof buf - 1) n = (int)sizeof buf - 1;
    buf[n] = 0;
    gfx_log("[gles] %s", buf);
}

/* ---- memory blocks (SceKernel) ----------------------------------------------------------------- */
typedef struct PmBlock {
    SceUID uid;
    void *ptr;
    u32 size;
    int used;
} PmBlock;
static PmBlock s_blocks[256];
static SceUID s_next_uid = 1;

SceUID sceKernelAllocMemBlock(const char *name, SceKernelMemBlockType type, SceSize size, void *opt)
{
    (void)name; (void)type; (void)opt;
    if (!size) return -1;
    for (int i = 0; i < (int)(sizeof s_blocks / sizeof s_blocks[0]); i++) {
        if (s_blocks[i].used) continue;
        void *p = NULL;
        size_t al = 4096;
        if (posix_memalign(&p, al, (size + al - 1u) & ~(al - 1u)) != 0 || !p) return -1;
        s_blocks[i].uid = s_next_uid++;
        s_blocks[i].ptr = p;
        s_blocks[i].size = (u32)((size + al - 1u) & ~(al - 1u));
        s_blocks[i].used = 1;
        return s_blocks[i].uid;
    }
    return -1;
}

int sceKernelGetMemBlockBase(SceUID uid, void **basep)
{
    if (!basep) return -1;
    for (int i = 0; i < (int)(sizeof s_blocks / sizeof s_blocks[0]); i++)
        if (s_blocks[i].used && s_blocks[i].uid == uid) { *basep = s_blocks[i].ptr; return 0; }
    *basep = NULL;
    return -1;
}

int sceKernelFreeMemBlock(SceUID uid)
{
    for (int i = 0; i < (int)(sizeof s_blocks / sizeof s_blocks[0]); i++) {
        if (!s_blocks[i].used || s_blocks[i].uid != uid) continue;
        pm_memory_freed(s_blocks[i].ptr, s_blocks[i].size);
        free(s_blocks[i].ptr);
        s_blocks[i].used = 0;
        s_blocks[i].ptr = NULL;
        return 0;
    }
    return -1;
}

int sceKernelGetFreeMemorySize(SceKernelFreeMemorySizeInfo *info)
{
    if (!info) return -1;
    info->size_user = 0;
    info->size_cdram = 0;
    info->size_phycont = 0;
    return 0;
}

SceUInt64 sceKernelGetProcessTimeWide(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (SceUInt64)ts.tv_sec * 1000000ull + (SceUInt64)ts.tv_nsec / 1000ull;
}

SceUID sceKernelGetThreadId(void) { return (SceUID)(uintptr_t)pthread_self(); }
int sceKernelExitProcess(int res) { osk_platform_shutdown(); exit(res); }
int sceKernelPowerTick(int type) { (void)type; return 0; }

void sceClibPrintf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

/* ---- posix file wrappers for the diagnostic files (ux0:data/opensk -> gamedata/) --------------- */
static void pm_map_path(char *out, size_t cap, const char *path)
{
    if (!path) { if (cap) out[0] = 0; return; }
    const char *pre = "ux0:data/opensk/";
    const size_t pl = strlen(pre);
    if (!strncmp(path, pre, pl))
        snprintf(out, cap, "%s%s", osk_data_root(), path + pl);
    else
        snprintf(out, cap, "%s", path);
}

SceUID sceIoOpen(const char *file, int flags, int mode)
{
    char path[1024];
    pm_map_path(path, sizeof path, file);
    int oflags = 0;
    if ((flags & 3) == 0) oflags = O_RDONLY;
    else oflags = O_WRONLY;
    if (flags & 0x0200) oflags |= O_CREAT;
    if (flags & 0x0400) oflags |= O_TRUNC;
    int fd = open(path, oflags, mode ? mode : 0666);
    return fd >= 0 ? (SceUID)fd : -1;
}
int sceIoRead(SceUID fd, void *data, SceSize size)
{
    int r = (int)read((int)fd, data, size);
    return r;
}
int sceIoWrite(SceUID fd, const void *data, SceSize size)
{
    return (int)write((int)fd, data, size);
}
int sceIoClose(SceUID fd) { return close((int)fd); }
int sceIoGetstat(const char *path, SceIoStat *st_out)
{
    char p[1024];
    pm_map_path(p, sizeof p, path);
    struct stat st;
    if (stat(p, &st) != 0) return -1;
    if (st_out) {
        memset(st_out, 0, sizeof *st_out);
        st_out->st_mode = (unsigned int)st.st_mode;
        st_out->st_size = (long long)st.st_size;
    }
    return 0;
}
int sceIoMkdir(const char *path, int mode)
{
    char p[1024];
    pm_map_path(p, sizeof p, path);
    return mkdir(p, mode) == 0 ? 0 : -1;
}

/* ---- notification region / init ---------------------------------------------------------------- */
static u32 s_notify[512];
static SceGxmInitializeParams s_params;
static int s_gxm_init;
static int s_scene_depth;

int pm_gl_ready(void) { return s_gxm_init; }
int pm_scene_depth(void) { return s_scene_depth; }

int sceGxmInitialize(const SceGxmInitializeParams *params)
{
    if (!params) return SCE_GXM_ERROR_INVALID_POINTER;
    s_params = *params;
    s_gxm_init = 1;
    memset(s_notify, 0, sizeof s_notify);
    pm_shaders_init();
    return 0;
}
int sceGxmTerminate(void)
{
    pm_gl_shutdown();
    s_gxm_init = 0;
    return 0;
}
volatile unsigned int *sceGxmGetNotificationRegion(void) { return s_notify; }
int sceGxmNotificationWait(const SceGxmNotification *n)
{
    if (!n || !n->address) return SCE_GXM_ERROR_INVALID_POINTER;
    for (u32 spin = 0; *n->address != n->value; spin++) {
        if (spin > 1000000u) return 0;
        usleep(100);
    }
    return 0;
}
int sceGxmMapMemory(void *base, SceSize size, SceGxmMemoryAttribFlags attr) { (void)base; (void)size; (void)attr; return 0; }
int sceGxmUnmapMemory(void *base) { (void)base; return 0; }
int sceGxmMapVertexUsseMemory(void *base, SceSize size, unsigned int *offset) { (void)base; (void)size; if (offset) *offset = 0; return 0; }
int sceGxmUnmapVertexUsseMemory(void *base) { (void)base; return 0; }
int sceGxmMapFragmentUsseMemory(void *base, SceSize size, unsigned int *offset) { (void)base; (void)size; if (offset) *offset = 0; return 0; }
int sceGxmUnmapFragmentUsseMemory(void *base) { (void)base; return 0; }
int sceGxmCreateRenderTarget(const SceGxmRenderTargetParams *p, SceGxmRenderTarget **out)
{
    if (!p || !out || !p->width || !p->height) return SCE_GXM_ERROR_INVALID_VALUE;
    SceGxmRenderTarget *rt = (SceGxmRenderTarget *)calloc(1, sizeof *rt);
    if (!rt) return SCE_GXM_ERROR_OUT_OF_MEMORY;
    rt->width = p->width; rt->height = p->height; rt->scenes = p->scenesPerFrame;
    *out = rt;
    return 0;
}
int sceGxmDestroyRenderTarget(SceGxmRenderTarget *rt)
{
    free(rt);
    return 0;
}
int sceGxmSyncObjectCreate(SceGxmSyncObject **out)
{
    if (!out) return SCE_GXM_ERROR_INVALID_POINTER;
    SceGxmSyncObject *s = (SceGxmSyncObject *)calloc(1, sizeof *s);
    if (!s) return SCE_GXM_ERROR_OUT_OF_MEMORY;
    static u32 id;
    s->id = ++id;
    s->live = 1;
    *out = s;
    return 0;
}
int sceGxmSyncObjectDestroy(SceGxmSyncObject *s)
{
    if (s) s->live = 0;
    free(s);
    return 0;
}
int sceGxmDisplayQueueAddEntry(SceGxmSyncObject *old_, SceGxmSyncObject *new_, const void *data)
{
    (void)old_; (void)new_;
    if (!data) return 0;
    if (s_params.displayQueueCallback) s_params.displayQueueCallback(data);
    return 0;
}
int sceGxmDisplayQueueFinish(void)
{
    glFinish();
    return 0;
}

/* ---- patcher / programs ------------------------------------------------------------------------ */
int sceGxmShaderPatcherCreate(const SceGxmShaderPatcherParams *p, SceGxmShaderPatcher **out)
{
    if (!p || !out) return SCE_GXM_ERROR_INVALID_POINTER;
    SceGxmShaderPatcher *sp = (SceGxmShaderPatcher *)calloc(1, sizeof *sp);
    if (!sp) return SCE_GXM_ERROR_OUT_OF_MEMORY;
    sp->live = 1;
    *out = sp;
    return 0;
}
int sceGxmShaderPatcherDestroy(SceGxmShaderPatcher *sp)
{
    free(sp);
    return 0;
}
int sceGxmShaderPatcherRegisterProgram(SceGxmShaderPatcher *sp, const SceGxmProgram *programHeader, SceGxmShaderPatcherId *programId)
{
    (void)sp;
    if (!programHeader || !programId) return SCE_GXM_ERROR_INVALID_POINTER;
    SceGxmRegisteredProgram *r = (SceGxmRegisteredProgram *)calloc(1, sizeof *r);
    if (!r) return SCE_GXM_ERROR_OUT_OF_MEMORY;
    r->gxp = programHeader;
    r->live = 1;
    *programId = r;
    return 0;
}
int sceGxmShaderPatcherUnregisterProgram(SceGxmShaderPatcher *sp, SceGxmShaderPatcherId programId)
{
    (void)sp;
    free(programId);
    return 0;
}
int sceGxmShaderPatcherCreateVertexProgram(SceGxmShaderPatcher *sp, SceGxmShaderPatcherId programId,
                                           const SceGxmVertexAttribute *attributes, unsigned int attributeCount,
                                           const SceGxmVertexStream *streams, unsigned int streamCount,
                                           SceGxmVertexProgram **vertexProgram)
{
    (void)sp;
    if (!programId || !vertexProgram || !streams || !streamCount) return SCE_GXM_ERROR_INVALID_VALUE;
    if (attributeCount > SCE_GXM_MAX_VERTEX_ATTRIBUTES || streamCount > 4) return SCE_GXM_ERROR_INVALID_VALUE;
    SceGxmVertexProgram *vp = (SceGxmVertexProgram *)calloc(1, sizeof *vp);
    if (!vp) return SCE_GXM_ERROR_OUT_OF_MEMORY;
    vp->gxp = programId->gxp;
    vp->nattr = attributeCount;
    vp->nstream = streamCount;
    if (attributes) memcpy(vp->attr, attributes, attributeCount * sizeof *attributes);
    memcpy(vp->stream, streams, streamCount * sizeof *streams);
    for (u32 i = 0; i < streamCount; i++) {
        if (streams[i].indexSource == SCE_GXM_INDEX_SOURCE_INSTANCE_16BIT ||
            streams[i].indexSource == SCE_GXM_INDEX_SOURCE_INSTANCE_32BIT)
            vp->stream_inst_mask |= (u8)(1u << i);
    }
    for (u32 i = 0; i < attributeCount; i++) {
        if (attributes[i].streamIndex < 4) vp->stream_used_mask |= (u8)(1u << attributes[i].streamIndex);
    }
    *vertexProgram = vp;
    return 0;
}
int sceGxmShaderPatcherCreateFragmentProgram(SceGxmShaderPatcher *sp, SceGxmShaderPatcherId programId,
                                             SceGxmOutputRegisterFormat outputFormat, SceGxmMultisampleMode multisampleMode,
                                             const SceGxmBlendInfo *blendInfo, const SceGxmProgram *vertexProgram,
                                             SceGxmFragmentProgram **fragmentProgram)
{
    (void)sp; (void)multisampleMode;
    if (!programId || !fragmentProgram) return SCE_GXM_ERROR_INVALID_POINTER;
    SceGxmFragmentProgram *fp = (SceGxmFragmentProgram *)calloc(1, sizeof *fp);
    if (!fp) return SCE_GXM_ERROR_OUT_OF_MEMORY;
    fp->gxp = programId->gxp;
    fp->out_fmt = outputFormat;
    fp->vertex_gxp = vertexProgram;
    if (blendInfo) {
        fp->blend = *blendInfo;
        fp->has_blend = 1;
    }
    *fragmentProgram = fp;
    return 0;
}
int sceGxmShaderPatcherReleaseVertexProgram(SceGxmShaderPatcher *sp, SceGxmVertexProgram *vp)
{
    (void)sp;
    free(vp);
    return 0;
}
int sceGxmShaderPatcherReleaseFragmentProgram(SceGxmShaderPatcher *sp, SceGxmFragmentProgram *fp)
{
    (void)sp;
    free(fp);
    return 0;
}
unsigned int sceGxmShaderPatcherGetVertexUsseMemAllocated(const SceGxmShaderPatcher *sp) { (void)sp; return 0; }
unsigned int sceGxmShaderPatcherGetFragmentUsseMemAllocated(const SceGxmShaderPatcher *sp) { (void)sp; return 0; }

/* ---- textures ---------------------------------------------------------------------------------- */
static int texture_init_common(SceGxmTexture *t, const void *data, SceGxmTextureFormat f, unsigned int w, unsigned int h,
                               unsigned int mips, unsigned int layout)
{
    if (!t) return SCE_GXM_ERROR_INVALID_POINTER;
    if (!data || !w || !h || w > 4096u || h > 4096u) return SCE_GXM_ERROR_INVALID_VALUE;
    memset(t, 0, sizeof *t);
    t->data = data;
    t->format = (unsigned int)f;
    t->width = w;
    t->height = h;
    t->mip_count = mips;
    t->layout = layout;
    t->min_filter = SCE_GXM_TEXTURE_FILTER_POINT;
    t->mag_filter = SCE_GXM_TEXTURE_FILTER_POINT;
    t->mip_filter = SCE_GXM_TEXTURE_MIP_FILTER_DISABLED;
    t->uaddr = layout == 3 ? SCE_GXM_TEXTURE_ADDR_CLAMP : SCE_GXM_TEXTURE_ADDR_REPEAT;
    t->vaddr = layout == 3 ? SCE_GXM_TEXTURE_ADDR_CLAMP : SCE_GXM_TEXTURE_ADDR_REPEAT;
    t->lod_bias = 31;
    pm_texture_note_init(t);
    return 0;
}
int sceGxmTextureInitSwizzled(SceGxmTexture *t, const void *d, SceGxmTextureFormat f, unsigned int w, unsigned int h, unsigned int m)
{ return texture_init_common(t, d, f, w, h, m, 0); }
int sceGxmTextureInitSwizzledArbitrary(SceGxmTexture *t, const void *d, SceGxmTextureFormat f, unsigned int w, unsigned int h, unsigned int m)
{ return texture_init_common(t, d, f, w, h, m, 0); }
int sceGxmTextureInitLinear(SceGxmTexture *t, const void *d, SceGxmTextureFormat f, unsigned int w, unsigned int h, unsigned int m)
{ return texture_init_common(t, d, f, w, h, m, 1); }
int sceGxmTextureInitTiled(SceGxmTexture *t, const void *d, SceGxmTextureFormat f, unsigned int w, unsigned int h, unsigned int m)
{ return texture_init_common(t, d, f, w, h, m, 2); }
int sceGxmTextureInitCube(SceGxmTexture *t, const void *d, SceGxmTextureFormat f, unsigned int w, unsigned int h, unsigned int m)
{ return texture_init_common(t, d, f, w, h, m, 3); }
int sceGxmTextureSetMinFilter(SceGxmTexture *t, SceGxmTextureFilter v) { t->min_filter = (unsigned)v; return 0; }
int sceGxmTextureSetMagFilter(SceGxmTexture *t, SceGxmTextureFilter v) { t->mag_filter = (unsigned)v; return 0; }
int sceGxmTextureSetMipFilter(SceGxmTexture *t, SceGxmTextureMipFilter v) { t->mip_filter = (unsigned)v; return 0; }
int sceGxmTextureSetUAddrMode(SceGxmTexture *t, SceGxmTextureAddrMode v) { t->uaddr = (unsigned)v; return 0; }
int sceGxmTextureSetVAddrMode(SceGxmTexture *t, SceGxmTextureAddrMode v) { t->vaddr = (unsigned)v; return 0; }
int sceGxmTextureSetLodBias(SceGxmTexture *t, unsigned int v) { t->lod_bias = v & 63u; return 0; }
unsigned int sceGxmTextureGetLodBias(const SceGxmTexture *t) { return t ? t->lod_bias : 31u; }
int sceGxmTextureSetMipmapCount(SceGxmTexture *t, unsigned int v)
{
    if (!v || v > 13u) return SCE_GXM_ERROR_INVALID_VALUE;
    t->mip_count = v;
    pm_texture_note_init(t);
    return 0;
}

/* ---- surfaces / state -------------------------------------------------------------------------- */
int sceGxmColorSurfaceInit(SceGxmColorSurface *s, SceGxmColorFormat f, SceGxmColorSurfaceType type,
                           SceGxmColorSurfaceScaleMode scale, SceGxmOutputRegisterSize reg, unsigned int w, unsigned int h,
                           unsigned int stride, void *data)
{
    (void)scale; (void)reg;
    if (!s || !data || !w || !h) return SCE_GXM_ERROR_INVALID_POINTER;
    memset(s, 0, sizeof *s);
    s->format = f;
    s->type = type;
    s->data = data;
    s->width = w; s->height = h; s->stride = stride;
    s->enabled = 1;
    return 0;
}
int sceGxmDepthStencilSurfaceInit(SceGxmDepthStencilSurface *s, SceGxmDepthStencilFormat f,
                                  SceGxmDepthStencilSurfaceType type, unsigned int stride, void *depth, void *stencil)
{
    if (!s || !depth) return SCE_GXM_ERROR_INVALID_POINTER;
    memset(s, 0, sizeof *s);
    s->format = f;
    s->type = type;
    s->stride = stride;
    s->depth_data = depth;
    s->stencil_data = stencil;
    s->background_depth = 1.0f;
    s->background_stencil = 0;
    s->enabled = 1;
    return 0;
}
void sceGxmDepthStencilSurfaceSetBackgroundDepth(SceGxmDepthStencilSurface *s, float d) { if (s) s->background_depth = d; }
void sceGxmDepthStencilSurfaceSetBackgroundStencil(SceGxmDepthStencilSurface *s, unsigned char v) { if (s) s->background_stencil = v; }
void sceGxmDepthStencilSurfaceSetForceLoadMode(SceGxmDepthStencilSurface *s, SceGxmDepthStencilForceLoadMode m)
{ if (s) s->force_load = (m == SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_ENABLED); }
void sceGxmDepthStencilSurfaceSetForceStoreMode(SceGxmDepthStencilSurface *s, SceGxmDepthStencilForceStoreMode m)
{ if (s) s->force_store = (m == SCE_GXM_DEPTH_STENCIL_FORCE_STORE_ENABLED); }
int sceGxmPadHeartbeat(const SceGxmColorSurface *s, SceGxmSyncObject *sync) { (void)s; (void)sync; return 0; }

/* ---- GL state cache ---------------------------------------------------------------------------- */
typedef struct GlState {
    int init;
    GLuint fbo;
    GLuint prog, vao;
    int blend_on;
    GLenum bsrc_rgb, bdst_rgb, bsrc_a, bdst_a, beq_rgb, beq_a;
    int depth_test;
    GLenum depth_func;
    int depth_mask;
    int stencil_test;
    GLenum st_func[2], st_sfail[2], st_zfail[2], st_pass[2];
    GLint st_ref[2];
    GLuint st_rmask[2], st_wmask[2];
    int cull_on;
    GLenum cull_face;
    GLboolean color_mask[4];
    int scissor_on;
    GLint scissor[4];
    GLint viewport[4];
    float depth_range[2];
    int poly_on;
    float poly_factor, poly_units;
    u32 enabled_attribs;
    GLuint array_buf, elem_buf;
    struct {
        GLuint buf;
        uintptr_t off;
        GLsizei stride;
        GLint size;
        GLenum type;
        GLboolean norm;
        int divisor;
        u8 valid;
    } attr[16];
    int active_unit;
    GLuint unit_tex[16];
    GLenum unit_target[16];
    GLuint unit_sampler[16];
} GlState;
static GlState G;

static void gl_bind_fbo(GLuint fbo)
{
    if (G.fbo != fbo) {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        G.fbo = fbo;
    }
}

void pm_gl_invalidate(void)
{
    G.init = 0;
}

static void gl_state_begin_draw(void)
{
    if (!G.init) {
        G.init = 1;
        G.prog = 0;
        G.vao = 0;
        G.blend_on = -1;
        G.depth_test = -1;
        G.depth_func = 0;
        G.depth_mask = -1;
        G.stencil_test = -1;
        for (int i = 0; i < 2; i++) {
            G.st_func[i] = 0xFFFFu;
            G.st_sfail[i] = G.st_zfail[i] = G.st_pass[i] = 0xFFFFu;
            G.st_ref[i] = -1;
            G.st_rmask[i] = G.st_wmask[i] = 0xFFFFFFFFu;
        }
        G.cull_on = -1;
        G.cull_face = 0;
        G.color_mask[0] = G.color_mask[1] = G.color_mask[2] = G.color_mask[3] = 2;
        G.scissor_on = -1;
        G.scissor[0] = G.scissor[1] = G.scissor[2] = G.scissor[3] = -1;
        G.viewport[0] = G.viewport[1] = G.viewport[2] = G.viewport[3] = -1;
        G.depth_range[0] = G.depth_range[1] = -1.f;
        G.poly_on = -1;
        G.poly_factor = G.poly_units = 0.f;
        G.enabled_attribs = 0;
        for (int i = 0; i < 16; i++) glDisableVertexAttribArray(i);
        G.array_buf = 0;
        G.elem_buf = 0;
        for (int i = 0; i < 16; i++) G.attr[i].valid = 0;
        G.active_unit = -1;
        for (int i = 0; i < 16; i++) {
            G.unit_tex[i] = 0;
            G.unit_target[i] = 0;
            G.unit_sampler[i] = 0;
        }
        glFrontFace(GL_CW);
        G.fbo = 0; /* caller has bound the scene FBO; force a rebind via g_bind below if different */
        G.fbo = ~0u;
    }
}

static GLenum map_depth_func(u8 f)
{
    static const GLenum k[8] = {GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
    return f < 8 ? k[f] : GL_ALWAYS;
}
static GLenum map_stencil_func(u8 f)
{
    static const GLenum k[8] = {GL_NEVER, GL_LESS, GL_EQUAL, GL_LEQUAL, GL_GREATER, GL_NOTEQUAL, GL_GEQUAL, GL_ALWAYS};
    return f < 8 ? k[f] : GL_ALWAYS;
}
static GLenum map_stencil_op(u8 o)
{
    static const GLenum k[8] = {GL_KEEP, GL_ZERO, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT, GL_INCR_WRAP, GL_DECR_WRAP};
    return o < 8 ? k[o] : GL_KEEP;
}
static GLenum map_blend_func(u8 f)
{
    switch (f) {
    case SCE_GXM_BLEND_FUNC_SUBTRACT: return GL_FUNC_SUBTRACT;
    case SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT: return GL_FUNC_REVERSE_SUBTRACT;
    case SCE_GXM_BLEND_FUNC_MIN: return GL_MIN;
    case SCE_GXM_BLEND_FUNC_MAX: return GL_MAX;
    default: return GL_FUNC_ADD;
    }
}
static GLenum map_blend_factor(u8 f)
{
    switch (f) {
    case SCE_GXM_BLEND_FACTOR_ZERO: return GL_ZERO;
    case SCE_GXM_BLEND_FACTOR_ONE: return GL_ONE;
    case SCE_GXM_BLEND_FACTOR_SRC_COLOR: return GL_SRC_COLOR;
    case SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR: return GL_ONE_MINUS_SRC_COLOR;
    case SCE_GXM_BLEND_FACTOR_SRC_ALPHA: return GL_SRC_ALPHA;
    case SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA: return GL_ONE_MINUS_SRC_ALPHA;
    case SCE_GXM_BLEND_FACTOR_DST_COLOR: return GL_DST_COLOR;
    case SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR: return GL_ONE_MINUS_DST_COLOR;
    case SCE_GXM_BLEND_FACTOR_DST_ALPHA: return GL_DST_ALPHA;
    case SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA: return GL_ONE_MINUS_DST_ALPHA;
    case SCE_GXM_BLEND_FACTOR_SRC_ALPHA_SATURATE: return GL_SRC_ALPHA_SATURATE;
    default: return GL_ONE;
    }
}

static void apply_draw_state(PmContext *c, const SceGxmFragmentProgram *fp)
{
    gl_state_begin_draw();
    gl_bind_fbo(c->surface ? pm_surface_fbo(c->surface) : 0);

    /* viewport (GXM: x_win = xo + xs*ndc.x, row = yo + ys*ndc.y with ys < 0; y is already flipped in GLSL) */
    float xs = c->vp_scale[0], ys = c->vp_scale[1];
    GLint vx = (GLint)lroundf((float)c->origin_x + c->vp_off[0] - xs);
    GLint vy = (GLint)lroundf((float)c->origin_y + c->vp_off[1] + ys);
    GLint vw = (GLint)lroundf(2.f * xs);
    GLint vh = (GLint)lroundf(-2.f * ys);
    if (vw < 1) vw = 1;
    if (vh < 1) vh = 1;
    if (G.viewport[0] != vx || G.viewport[1] != vy || G.viewport[2] != vw || G.viewport[3] != vh) {
        glViewport(vx, vy, vw, vh);
        G.viewport[0] = vx; G.viewport[1] = vy; G.viewport[2] = vw; G.viewport[3] = vh;
    }
    float z0 = c->vp_off[2], z1 = c->vp_off[2] + c->vp_scale[2];
    if (G.depth_range[0] != z0 || G.depth_range[1] != z1) {
        glDepthRangef(z0, z1);
        G.depth_range[0] = z0; G.depth_range[1] = z1;
    }

    /* scissor / region clip */
    int sc_on = 0;
    GLint sx = 0, sy = 0, sw = c->surf_w, sh = c->surf_h;
    if (c->clip_mode == 2) { /* OUTSIDE = keep only inside the rectangle */
        sc_on = 1;
        sx = c->origin_x + (GLint)c->clip[0];
        sy = c->origin_y + (GLint)c->clip[1];
        sw = (GLint)(c->clip[2] >= c->clip[0] ? c->clip[2] - c->clip[0] + 1u : 0u);
        sh = (GLint)(c->clip[3] >= c->clip[1] ? c->clip[3] - c->clip[1] + 1u : 0u);
    } else if (c->clip_mode == 1) { /* ALL: clip everything */
        sc_on = 1;
        sx = sy = 0; sw = sh = 0;
    } else if (c->clip_mode == 3) { /* INSIDE: not used by the OpenSK renderer; keep everything */
        sc_on = 0;
    }
    if (G.scissor_on != sc_on || (sc_on && (G.scissor[0] != sx || G.scissor[1] != sy || G.scissor[2] != sw || G.scissor[3] != sh))) {
        if (sc_on) {
            glEnable(GL_SCISSOR_TEST);
            glScissor(sx, sy, sw, sh);
            G.scissor[0] = sx; G.scissor[1] = sy; G.scissor[2] = sw; G.scissor[3] = sh;
        } else {
            glDisable(GL_SCISSOR_TEST);
        }
        G.scissor_on = sc_on;
    }

    /* depth test / write */
    int depth_test = c->has_depth;
    GLenum dfunc = map_depth_func(c->depth_func);
    int dmask = (c->has_depth && c->depth_write) ? 1 : 0;
    if (G.depth_test != depth_test) {
        if (depth_test) glEnable(GL_DEPTH_TEST);
        else glDisable(GL_DEPTH_TEST);
        G.depth_test = depth_test;
    }
    if (depth_test && G.depth_func != dfunc) {
        glDepthFunc(dfunc);
        G.depth_func = dfunc;
    }
    if (G.depth_mask != dmask) {
        glDepthMask(dmask ? GL_TRUE : GL_FALSE);
        G.depth_mask = dmask;
    }

    /* stencil */
    int stencil_test = c->has_depth ? 1 : 0;
    if (G.stencil_test != stencil_test) {
        if (stencil_test) glEnable(GL_STENCIL_TEST);
        else glDisable(GL_STENCIL_TEST);
        G.stencil_test = stencil_test;
    }
    if (stencil_test) {
        const PmStencilState *st[2] = {&c->stencil, c->two_sided ? &c->back_stencil : &c->stencil};
        for (int f = 0; f < 2; f++) {
            const u8 func = st[f]->func;
            const GLenum glf = map_stencil_func(func);
            if (G.st_func[f] != glf) {
                glStencilFuncSeparate(f == 0 ? GL_FRONT : GL_BACK, glf, (GLint)st[f]->ref, (GLuint)st[f]->read);
                G.st_func[f] = glf;
                G.st_ref[f] = st[f]->ref;
                G.st_rmask[f] = st[f]->read;
            } else {
                if (G.st_ref[f] != (GLint)st[f]->ref || G.st_rmask[f] != (GLuint)st[f]->read) {
                    glStencilFuncSeparate(f == 0 ? GL_FRONT : GL_BACK, glf, (GLint)st[f]->ref, (GLuint)st[f]->read);
                    G.st_ref[f] = st[f]->ref;
                    G.st_rmask[f] = st[f]->read;
                }
            }
            const GLenum sf = map_stencil_op(st[f]->sfail), zf = map_stencil_op(st[f]->zfail), pf = map_stencil_op(st[f]->pass);
            if (G.st_sfail[f] != sf || G.st_zfail[f] != zf || G.st_pass[f] != pf) {
                glStencilOpSeparate(f == 0 ? GL_FRONT : GL_BACK, sf, zf, pf);
                G.st_sfail[f] = sf; G.st_zfail[f] = zf; G.st_pass[f] = pf;
            }
            if (G.st_wmask[f] != (GLuint)st[f]->write) {
                glStencilMaskSeparate(f == 0 ? GL_FRONT : GL_BACK, (GLuint)st[f]->write);
                G.st_wmask[f] = st[f]->write;
            }
        }
        if (!c->two_sided) {
            /* keep the back state equal to the front state */
        }
    }

    /* cull */
    int cull_on = c->cull != SCE_GXM_CULL_NONE;
    GLenum cull_face = c->cull == SCE_GXM_CULL_CW ? GL_BACK : GL_FRONT;
    if (G.cull_on != cull_on) {
        if (cull_on) glEnable(GL_CULL_FACE);
        else glDisable(GL_CULL_FACE);
        G.cull_on = cull_on;
    }
    if (cull_on && G.cull_face != cull_face) {
        glCullFace(cull_face);
        G.cull_face = cull_face;
    }

    /* polygon offset */
    int poly_on = (c->depth_bias_factor != 0 || c->depth_bias_units != 0) ? 1 : 0;
    if (G.poly_on != poly_on) {
        if (poly_on) glEnable(GL_POLYGON_OFFSET_FILL);
        else glDisable(GL_POLYGON_OFFSET_FILL);
        G.poly_on = poly_on;
    }
    if (poly_on) {
        float pf = (float)c->depth_bias_factor, pu = (float)c->depth_bias_units;
        if (G.poly_factor != pf || G.poly_units != pu) {
            glPolygonOffset(pf, pu);
            G.poly_factor = pf; G.poly_units = pu;
        }
    }

    /* blending & color mask (from fragment program + fragment enable state) */
    GLboolean cm[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    int blend_on = 0;
    GLenum bsr = GL_ONE, bdr = GL_ZERO, bsa = GL_ONE, bda = GL_ZERO, ber = GL_FUNC_ADD, bea = GL_FUNC_ADD;
    int frag_enabled = c->front_frag || c->back_frag;
    if (!frag_enabled) {
        cm[0] = cm[1] = cm[2] = cm[3] = GL_FALSE;
    } else if (fp->has_blend) {
        const SceGxmBlendInfo *b = &fp->blend;
        cm[0] = (b->colorMask & SCE_GXM_COLOR_MASK_R) ? GL_TRUE : GL_FALSE;
        cm[1] = (b->colorMask & SCE_GXM_COLOR_MASK_G) ? GL_TRUE : GL_FALSE;
        cm[2] = (b->colorMask & SCE_GXM_COLOR_MASK_B) ? GL_TRUE : GL_FALSE;
        cm[3] = (b->colorMask & SCE_GXM_COLOR_MASK_A) ? GL_TRUE : GL_FALSE;
        bsr = map_blend_factor(b->colorSrc); bdr = map_blend_factor(b->colorDst);
        bsa = map_blend_factor(b->alphaSrc); bda = map_blend_factor(b->alphaDst);
        ber = map_blend_func(b->colorFunc); bea = map_blend_func(b->alphaFunc);
        const int noop = ber == GL_FUNC_ADD && bea == GL_FUNC_ADD && (bsr == GL_ONE || bsr == GL_ZERO) &&
                         (bdr == GL_ZERO || bdr == GL_ONE) && bsr != bdr &&
                         (bsa == GL_ONE || bsa == GL_ZERO) && (bda == GL_ZERO || bda == GL_ONE) && bsa != bda;
        blend_on = !noop && (cm[0] || cm[1] || cm[2] || cm[3]);
        if (blend_on) {
            blend_on = 1;
        }
    }
    if (G.color_mask[0] != cm[0] || G.color_mask[1] != cm[1] || G.color_mask[2] != cm[2] || G.color_mask[3] != cm[3]) {
        glColorMask(cm[0], cm[1], cm[2], cm[3]);
        G.color_mask[0] = cm[0]; G.color_mask[1] = cm[1]; G.color_mask[2] = cm[2]; G.color_mask[3] = cm[3];
    }
    if (G.blend_on != blend_on) {
        if (blend_on) glEnable(GL_BLEND);
        else glDisable(GL_BLEND);
        G.blend_on = blend_on;
    }
    if (blend_on) {
        if (G.bsrc_rgb != bsr || G.bdst_rgb != bdr || G.bsrc_a != bsa || G.bdst_a != bda) {
            glBlendFuncSeparate(bsr, bdr, bsa, bda);
            G.bsrc_rgb = bsr; G.bdst_rgb = bdr; G.bsrc_a = bsa; G.bdst_a = bda;
        }
        if (G.beq_rgb != ber || G.beq_a != bea) {
            glBlendEquationSeparate(ber, bea);
            G.beq_rgb = ber; G.beq_a = bea;
        }
    }
}

static GLuint s_white_tex;
static GLuint white_texture(void)
{
    if (!s_white_tex) {
        glGenTextures(1, &s_white_tex);
        GLint prev_active = GL_TEXTURE0;
        glGetIntegerv(GL_ACTIVE_TEXTURE, &prev_active);
        glActiveTexture(GL_TEXTURE15);
        glBindTexture(GL_TEXTURE_2D, s_white_tex);
        u8 px[4] = {255, 255, 255, 255};
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glActiveTexture((GLenum)prev_active);
    }
    return s_white_tex;
}

static void bind_texture_unit(int unit, GLenum target, GLuint tex, GLuint sampler)
{
    if (G.active_unit != unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        G.active_unit = unit;
    }
    if (G.unit_tex[unit] != tex || G.unit_target[unit] != target) {
        glBindTexture(target, tex);
        G.unit_tex[unit] = tex;
        G.unit_target[unit] = target;
    }
    if (G.unit_sampler[unit] != sampler) {
        glBindSampler((GLuint)unit, sampler);
        G.unit_sampler[unit] = sampler;
    }
}

/* ---- context / state setters ------------------------------------------------------------------- */
static GLuint s_ubo[2];
static const void *s_ubo_last_ptr[2];
static int s_ubo_ready;

static void ensure_ubo(void)
{
    if (s_ubo_ready) return;
    s_ubo_ready = 1;
    glGenBuffers(2, s_ubo);
    glBindBuffer(GL_UNIFORM_BUFFER, s_ubo[0]);
    glBufferData(GL_UNIFORM_BUFFER, 1024, NULL, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 1024, NULL);
    glBindBuffer(GL_UNIFORM_BUFFER, s_ubo[1]);
    glBufferData(GL_UNIFORM_BUFFER, 128, NULL, GL_DYNAMIC_DRAW);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, 128, NULL);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, s_ubo[0]);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, s_ubo[1]);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

int sceGxmCreateContext(const SceGxmContextParams *p, SceGxmContext **out)
{
    if (!p || !out) return SCE_GXM_ERROR_INVALID_POINTER;
    SceGxmContext *ctx = (SceGxmContext *)calloc(1, sizeof *ctx);
    if (!ctx) return SCE_GXM_ERROR_OUT_OF_MEMORY;
    PmContext *c = &ctx->c;
    c->depth_func = SCE_GXM_DEPTH_FUNC_LESS_EQUAL;
    c->back_depth_func = SCE_GXM_DEPTH_FUNC_LESS_EQUAL;
    c->depth_write = 1;
    c->back_depth_write = 1;
    c->front_frag = 1;
    c->back_frag = 1;
    c->cull = SCE_GXM_CULL_NONE;
    c->stencil.func = SCE_GXM_STENCIL_FUNC_ALWAYS;
    c->back_stencil.func = SCE_GXM_STENCIL_FUNC_ALWAYS;
    c->stencil.sfail = c->stencil.zfail = c->stencil.pass = SCE_GXM_STENCIL_OP_KEEP;
    c->back_stencil.sfail = c->back_stencil.zfail = c->back_stencil.pass = SCE_GXM_STENCIL_OP_KEEP;
    c->stencil.read = c->stencil.write = 0xFF;
    c->back_stencil.read = c->back_stencil.write = 0xFF;
    c->def[0] = c->def_buf[0];
    c->def[1] = c->def_buf[1];
    glGenVertexArrays(1, &c->vao);
    if (!c->vao) {
        free(ctx);
        return SCE_GXM_ERROR_OUT_OF_MEMORY;
    }
    ensure_ubo();
    *out = ctx;
    return 0;
}
int sceGxmDestroyContext(SceGxmContext *ctx)
{
    if (!ctx) return SCE_GXM_ERROR_INVALID_POINTER;
    if (ctx->c.vao) glDeleteVertexArrays(1, &ctx->c.vao);
    free(ctx);
    return 0;
}
int sceGxmSetVertexProgram(SceGxmContext *context, const SceGxmVertexProgram *vp)
{
    if (!context) return SCE_GXM_ERROR_INVALID_POINTER;
    context->c.vp = vp;
    context->c.def[0] = context->c.def_buf[0];
    return 0;
}
int sceGxmSetFragmentProgram(SceGxmContext *context, const SceGxmFragmentProgram *fp)
{
    if (!context) return SCE_GXM_ERROR_INVALID_POINTER;
    context->c.fp = fp;
    context->c.def[1] = context->c.def_buf[1];
    return 0;
}
int sceGxmReserveVertexDefaultUniformBuffer(SceGxmContext *context, void **out)
{
    if (!out) return SCE_GXM_ERROR_INVALID_POINTER;
    *out = NULL;
    if (!context) return SCE_GXM_ERROR_INVALID_POINTER;
    if (!context->c.in_scene) return SCE_GXM_ERROR_NOT_WITHIN_SCENE;
    context->c.def[0] = context->c.def_buf[0];
    memset(context->c.def_buf[0], 0, sizeof context->c.def_buf[0]);
    *out = context->c.def_buf[0];
    return 0;
}
int sceGxmReserveFragmentDefaultUniformBuffer(SceGxmContext *context, void **out)
{
    if (!out) return SCE_GXM_ERROR_INVALID_POINTER;
    *out = NULL;
    if (!context) return SCE_GXM_ERROR_INVALID_POINTER;
    if (!context->c.in_scene) return SCE_GXM_ERROR_NOT_WITHIN_SCENE;
    context->c.def[1] = context->c.def_buf[1];
    memset(context->c.def_buf[1], 0, sizeof context->c.def_buf[1]);
    *out = context->c.def_buf[1];
    return 0;
}
int sceGxmSetVertexStream(SceGxmContext *context, unsigned int streamIndex, const void *streamData)
{
    if (!context || streamIndex >= 4) return SCE_GXM_ERROR_INVALID_VALUE;
    context->c.streams[streamIndex] = streamData;
    return 0;
}
static int set_tex(SceGxmContext *ctx, int stage, unsigned int unit, const SceGxmTexture *t)
{
    if (!ctx || unit >= SCE_GXM_MAX_TEXTURE_UNITS) return SCE_GXM_ERROR_INVALID_VALUE;
    if (!t) return SCE_GXM_ERROR_INVALID_POINTER;
    PmContext *c = &ctx->c;
    if (stage == 0) {
        c->vtex_copy[unit] = *t;
        c->vtex[unit] = &c->vtex_copy[unit];
        c->vtex_set[unit] = 1;
    } else {
        c->ftex_copy[unit] = *t;
        c->ftex[unit] = &c->ftex_copy[unit];
        c->ftex_set[unit] = 1;
    }
    return 0;
}
int sceGxmSetVertexTexture(SceGxmContext *context, unsigned int i, const SceGxmTexture *t) { return set_tex(context, 0, i, t); }
int sceGxmSetFragmentTexture(SceGxmContext *context, unsigned int i, const SceGxmTexture *t) { return set_tex(context, 1, i, t); }
int sceGxmSetVertexUniformBuffer(SceGxmContext *context, unsigned int i, const void *buf)
{
    if (!context || i >= SCE_GXM_MAX_UNIFORM_BUFFERS) return SCE_GXM_ERROR_INVALID_VALUE;
    context->c.ubuf[0][i] = buf;
    context->c.ubuf_dirty[0][i] = 1;
    return 0;
}
int sceGxmSetFragmentUniformBuffer(SceGxmContext *context, unsigned int i, const void *buf)
{
    if (!context || i >= SCE_GXM_MAX_UNIFORM_BUFFERS) return SCE_GXM_ERROR_INVALID_VALUE;
    context->c.ubuf[1][i] = buf;
    context->c.ubuf_dirty[1][i] = 1;
    return 0;
}
void sceGxmSetFrontDepthFunc(SceGxmContext *context, SceGxmDepthFunc f) { if (context) context->c.depth_func = (u8)f; }
void sceGxmSetBackDepthFunc(SceGxmContext *context, SceGxmDepthFunc f) { if (context) context->c.back_depth_func = (u8)f; }
void sceGxmSetFrontFragmentProgramEnable(SceGxmContext *context, SceGxmFragmentProgramMode m)
{ if (context) context->c.front_frag = (m == SCE_GXM_FRAGMENT_PROGRAM_ENABLED); }
void sceGxmSetBackFragmentProgramEnable(SceGxmContext *context, SceGxmFragmentProgramMode m)
{ if (context) context->c.back_frag = (m == SCE_GXM_FRAGMENT_PROGRAM_ENABLED); }
void sceGxmSetFrontDepthWriteEnable(SceGxmContext *context, SceGxmDepthWriteMode m)
{ if (context) context->c.depth_write = (m == SCE_GXM_DEPTH_WRITE_ENABLED); }
void sceGxmSetBackDepthWriteEnable(SceGxmContext *context, SceGxmDepthWriteMode m)
{ if (context) context->c.back_depth_write = (m == SCE_GXM_DEPTH_WRITE_ENABLED); }
void sceGxmSetFrontStencilRef(SceGxmContext *context, unsigned int r) { if (context) context->c.stencil.ref = (u8)r; }
void sceGxmSetBackStencilRef(SceGxmContext *context, unsigned int r) { if (context) context->c.back_stencil.ref = (u8)r; }
void sceGxmSetFrontStencilFunc(SceGxmContext *context, SceGxmStencilFunc f, SceGxmStencilOp sf, SceGxmStencilOp zf,
                               SceGxmStencilOp pf, unsigned char rm, unsigned char wm)
{
    if (!context) return;
    context->c.stencil.func = (u8)f; context->c.stencil.sfail = (u8)sf; context->c.stencil.zfail = (u8)zf;
    context->c.stencil.pass = (u8)pf; context->c.stencil.read = rm; context->c.stencil.write = wm;
}
void sceGxmSetBackStencilFunc(SceGxmContext *context, SceGxmStencilFunc f, SceGxmStencilOp sf, SceGxmStencilOp zf,
                              SceGxmStencilOp pf, unsigned char rm, unsigned char wm)
{
    if (!context) return;
    context->c.back_stencil.func = (u8)f; context->c.back_stencil.sfail = (u8)sf; context->c.back_stencil.zfail = (u8)zf;
    context->c.back_stencil.pass = (u8)pf; context->c.back_stencil.read = rm; context->c.back_stencil.write = wm;
}
void sceGxmSetFrontDepthBias(SceGxmContext *context, int factor, int units)
{
    if (!context) return;
    context->c.depth_bias_factor = factor;
    context->c.depth_bias_units = units;
}
void sceGxmSetTwoSidedEnable(SceGxmContext *context, SceGxmTwoSidedMode m)
{ if (context) context->c.two_sided = (m == SCE_GXM_TWO_SIDED_ENABLED); }
void sceGxmSetViewport(SceGxmContext *context, float xo, float xs, float yo, float ys, float zo, float zs)
{
    if (!context) return;
    context->c.vp_off[0] = xo; context->c.vp_off[1] = yo; context->c.vp_off[2] = zo;
    context->c.vp_scale[0] = xs; context->c.vp_scale[1] = ys; context->c.vp_scale[2] = zs;
}
void sceGxmSetRegionClip(SceGxmContext *context, SceGxmRegionClipMode mode, unsigned int x0, unsigned int y0,
                         unsigned int x1, unsigned int y1)
{
    if (!context) return;
    context->c.clip_mode = (u8)((u32)mode >> 30);
    context->c.clip[0] = x0; context->c.clip[1] = y0; context->c.clip[2] = x1; context->c.clip[3] = y1;
}
void sceGxmSetCullMode(SceGxmContext *context, SceGxmCullMode m) { if (context) context->c.cull = (u8)m; }
void sceGxmFinish(SceGxmContext *context) { (void)context; glFinish(); }

/* ---- default uniform upload -------------------------------------------------------------------- */
static void upload_defaults(const SceGxmProgram *p, const GLint *locs, const u8 *buf)
{
    if (!p || !buf) return;
    for (u32 i = 0; i < p->nparams; i++) {
        const SceGxmProgramParameter *q = &p->param[i];
        if (q->category != SCE_GXM_PARAMETER_CATEGORY_UNIFORM || q->buffer != 14) continue;
        GLint loc = locs[i];
        if (loc < 0) continue;
        u32 n = (u32)q->comps * q->array;
        if (!n) continue;
        const u8 *src = buf + (u32)q->resource * 4u;
        if (q->type == SCE_GXM_PARAMETER_TYPE_F32) {
            const float *fp = (const float *)src;
            switch (q->comps) {
            case 4: glUniform4fv(loc, (GLsizei)q->array, fp); break;
            case 3: glUniform3fv(loc, (GLsizei)q->array, fp); break;
            case 2: glUniform2fv(loc, (GLsizei)q->array, fp); break;
            default: glUniform1fv(loc, (GLsizei)(q->array * (u32)q->comps), fp); break;
            }
        } else if (q->type == SCE_GXM_PARAMETER_TYPE_F16) {
            float tmp[64];
            if (n > 64u) n = 64u;
            const u16 *hp = (const u16 *)src;
            for (u32 k = 0; k < n; k++) tmp[k] = pm_half_to_float(hp[k]);
            /* GLSL declares half uniforms as float arrays/vectors */
            switch (q->comps) {
            case 4: glUniform4fv(loc, (GLsizei)q->array, tmp); break;
            case 3: glUniform3fv(loc, (GLsizei)q->array, tmp); break;
            case 2: glUniform2fv(loc, (GLsizei)q->array, tmp); break;
            default: glUniform1fv(loc, (GLsizei)(q->array * (u32)q->comps), tmp); break;
            }
        }
    }
}

/* ---- draw -------------------------------------------------------------------------------------- */
static const SceGxmProgramParameter *attr_param(const SceGxmProgram *p, u16 reg)
{
    for (u32 i = 0; i < p->nparams; i++)
        if (p->param[i].category == SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE && p->param[i].resource == reg)
            return &p->param[i];
    return NULL;
}

static GLenum attr_type(u8 fmt, GLboolean *norm, GLint *size)
{
    *norm = GL_FALSE;
    *size = 1;
    switch (fmt) {
    case SCE_GXM_ATTRIBUTE_FORMAT_U8: return GL_UNSIGNED_BYTE;
    case SCE_GXM_ATTRIBUTE_FORMAT_S8: return GL_BYTE;
    case SCE_GXM_ATTRIBUTE_FORMAT_U16: *size = 2; return GL_UNSIGNED_SHORT;
    case SCE_GXM_ATTRIBUTE_FORMAT_S16: *size = 2; return GL_SHORT;
    case SCE_GXM_ATTRIBUTE_FORMAT_U8N: *norm = GL_TRUE; return GL_UNSIGNED_BYTE;
    case SCE_GXM_ATTRIBUTE_FORMAT_S8N: *norm = GL_TRUE; return GL_BYTE;
    case SCE_GXM_ATTRIBUTE_FORMAT_U16N: *size = 2; *norm = GL_TRUE; return GL_UNSIGNED_SHORT;
    case SCE_GXM_ATTRIBUTE_FORMAT_S16N: *size = 2; *norm = GL_TRUE; return GL_SHORT;
    case SCE_GXM_ATTRIBUTE_FORMAT_F16: *size = 2; return GL_HALF_FLOAT;
    case SCE_GXM_ATTRIBUTE_FORMAT_F32: *size = 4; return GL_FLOAT;
    default: return GL_FLOAT;
    }
}

static void draw_common(SceGxmContext *ctx, SceGxmPrimitiveType prim, SceGxmIndexFormat fmt, const void *indexData,
                        unsigned int indexCount, unsigned int wrap)
{
    PmContext *c = &ctx->c;
    if (!c->in_scene || !c->vp || !c->fp || !c->surface) return;
    if (!indexData || !indexCount) return;
    const SceGxmVertexProgram *vp = c->vp;
    const SceGxmFragmentProgram *fp = c->fp;
    PmLinkedProgram *lp = pm_link_program(vp->gxp, fp->gxp);
    if (!lp || lp->failed || !lp->gl_prog) return;
    const int indexed32 = fmt == SCE_GXM_INDEX_FORMAT_U32;
    const u32 isize = indexed32 ? 4u : 2u;
    const int instanced = wrap != 0;
    const u32 draw_count = instanced ? wrap : indexCount;
    const u32 instances = instanced ? (indexCount / wrap) : 1u;
    if (!instances) return;

    /* max index (cached for static GPU buffers) */
    const u32 max_index = pm_index_max(indexData, draw_count, indexed32);

    /* resolve streams */
    PmBufferRef sref[4];
    memset(sref, 0, sizeof sref);
    for (u32 s = 0; s < 4; s++) {
        if (!(vp->stream_used_mask & (1u << s))) continue;
        if (s >= vp->nstream) continue;
        const void *ptr = c->streams[s];
        if (!ptr) return;
        const u32 stride = vp->stream[s].stride;
        if (!stride) continue;
        const int is_inst = (vp->stream_inst_mask & (1u << s)) != 0;
        u32 count = is_inst ? instances : (max_index + 1u);
        u32 need = count * stride;
        if (!need) continue;
        sref[s] = pm_buffer_resolve(ptr, need, 0);
        if (!sref[s].buf) return;
    }
    PmBufferRef ib = pm_buffer_resolve(indexData, draw_count * isize, 1);
    if (!ib.buf) return;

    /* state and program */
    apply_draw_state(c, fp);
    if (G.prog != lp->gl_prog) {
        glUseProgram(lp->gl_prog);
        G.prog = lp->gl_prog;
    }

    /* UBOs */
    ensure_ubo();
    for (int b = 0; b < 2; b++) {
        const void *ptr = NULL;
        if (vp->gxp->uses_ub_mask & (1u << b)) ptr = c->ubuf[0][b];
        if (!ptr && (fp->gxp->uses_ub_mask & (1u << b))) ptr = c->ubuf[1][b];
        if (!ptr) continue;
        if (s_ubo_last_ptr[b] != ptr || c->ubuf_dirty[0][b] || c->ubuf_dirty[1][b]) {
            const u32 size = b == 0 ? 1024u : 128u;
            glBindBuffer(GL_UNIFORM_BUFFER, s_ubo[b]);
            glBufferSubData(GL_UNIFORM_BUFFER, 0, size, ptr);
            s_ubo_last_ptr[b] = ptr;
            c->ubuf_dirty[0][b] = 0;
            c->ubuf_dirty[1][b] = 0;
        }
    }

    /* default uniforms */
    upload_defaults(vp->gxp, lp->vdef_loc, c->def[0]);
    upload_defaults(fp->gxp, lp->fdef_loc, c->def[1]);

    /* textures */
    gl_state_begin_draw();
    G.unit_tex[15] = 0;
    G.unit_target[15] = 0;
    for (int stage = 0; stage < 2; stage++) {
        const SceGxmProgram *g = stage == 0 ? vp->gxp : fp->gxp;
        for (u32 i = 0; i < g->nparams; i++) {
            const SceGxmProgramParameter *q = &g->param[i];
            if (q->category != SCE_GXM_PARAMETER_CATEGORY_SAMPLER) continue;
            u32 unit = q->resource;
            if (unit >= SCE_GXM_MAX_TEXTURE_UNITS) continue;
            const SceGxmTexture *t = stage == 0 ? (c->vtex_set[unit] ? c->vtex[unit] : NULL)
                                                : (c->ftex_set[unit] ? c->ftex[unit] : NULL);
            GLuint tex = 0;
            GLenum target = GL_TEXTURE_2D;
            int cube = 0;
            if (t) tex = pm_texture_resolve(t, &target, &cube);
            if (!tex) {
                tex = white_texture();
                target = GL_TEXTURE_2D;
            }
            GLuint sampler = 0;
            if (t) sampler = pm_texture_sampler(t, t->mip_count ? t->mip_count : 1u);
            bind_texture_unit(stage == 0 ? 8 + (int)unit : (int)unit, target, tex, sampler);
        }
    }

    /* vertex attributes */
    G.array_buf = 0;
    if (G.vao != c->vao) {
        glBindVertexArray(c->vao);
        G.vao = c->vao;
    }
    u32 used_mask = 0;
    for (u32 a = 0; a < vp->nattr; a++) {
        const SceGxmVertexAttribute *va = &vp->attr[a];
        const SceGxmProgramParameter *q = attr_param(vp->gxp, va->regIndex);
        if (!q) continue;
        const int loc = q->attr_index;
        if (loc < 0 || loc >= 16) continue;
        if (va->streamIndex >= 4 || !sref[va->streamIndex].buf) continue;
        GLboolean norm;
        GLint elem;
        GLenum type = attr_type(va->format, &norm, &elem);
        const GLsizei stride = (GLsizei)vp->stream[va->streamIndex].stride;
        const uintptr_t off = sref[va->streamIndex].offset + va->offset;
        const int divisor = (vp->stream_inst_mask & (1u << va->streamIndex)) ? 1 : 0;
        if (!(G.enabled_attribs & (1u << loc))) {
            glEnableVertexAttribArray((GLuint)loc);
            G.enabled_attribs |= 1u << loc;
            G.attr[loc].valid = 0;
        }
        if (!G.attr[loc].valid || G.attr[loc].buf != sref[va->streamIndex].buf || G.attr[loc].off != off ||
            G.attr[loc].stride != stride || G.attr[loc].size != (GLint)va->componentCount || G.attr[loc].type != type ||
            G.attr[loc].norm != norm) {
            if (G.array_buf != sref[va->streamIndex].buf) {
                glBindBuffer(GL_ARRAY_BUFFER, sref[va->streamIndex].buf);
                G.array_buf = sref[va->streamIndex].buf;
            }
            glVertexAttribPointer((GLuint)loc, (GLint)va->componentCount, type, norm, stride, (const void *)off);
            G.attr[loc].buf = sref[va->streamIndex].buf;
            G.attr[loc].off = off;
            G.attr[loc].stride = stride;
            G.attr[loc].size = (GLint)va->componentCount;
            G.attr[loc].type = type;
            G.attr[loc].norm = norm;
            G.attr[loc].valid = 1;
        }
        if (G.attr[loc].divisor != divisor) {
            glVertexAttribDivisor((GLuint)loc, (GLuint)divisor);
            G.attr[loc].divisor = divisor;
        }
        used_mask |= 1u << loc;
    }
    for (int loc = 0; loc < 16; loc++) {
        if ((G.enabled_attribs & (1u << loc)) && !(used_mask & (1u << loc))) {
            glDisableVertexAttribArray((GLuint)loc);
            G.enabled_attribs &= ~(1u << loc);
            G.attr[loc].valid = 0;
        }
    }
    if (G.elem_buf != ib.buf) {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib.buf);
        G.elem_buf = ib.buf;
    }

    glDrawElementsInstanced(GL_TRIANGLES, (GLsizei)draw_count, indexed32 ? GL_UNSIGNED_INT : GL_UNSIGNED_SHORT,
                            (const void *)ib.offset, (GLsizei)instances);
    (void)prim;
}

int sceGxmDraw(SceGxmContext *ctx, SceGxmPrimitiveType prim, SceGxmIndexFormat fmt, const void *indexData, unsigned int indexCount)
{
    if (!ctx) return SCE_GXM_ERROR_INVALID_POINTER;
    if (!ctx->c.in_scene) return SCE_GXM_ERROR_NOT_WITHIN_SCENE;
    draw_common(ctx, prim, fmt, indexData, indexCount, 0);
    return 0;
}
int sceGxmDrawInstanced(SceGxmContext *ctx, SceGxmPrimitiveType prim, SceGxmIndexFormat fmt, const void *indexData,
                        unsigned int indexCount, unsigned int indexWrap)
{
    if (!ctx) return SCE_GXM_ERROR_INVALID_POINTER;
    if (!ctx->c.in_scene) return SCE_GXM_ERROR_NOT_WITHIN_SCENE;
    if (!indexWrap || indexCount % indexWrap) return SCE_GXM_ERROR_INVALID_INDEX_COUNT;
    draw_common(ctx, prim, fmt, indexData, indexCount, indexWrap);
    return 0;
}

/* ---- scenes ------------------------------------------------------------------------------------ */
int sceGxmBeginScene(SceGxmContext *context, unsigned int flags, const SceGxmRenderTarget *rt, const void *validRegion,
                     SceGxmSyncObject *vertexSyncObject, SceGxmSyncObject *fragmentSyncObject,
                     const SceGxmColorSurface *colorSurface, const SceGxmDepthStencilSurface *depthStencil)
{
    (void)validRegion; (void)vertexSyncObject; (void)flags;
    if (!context) return SCE_GXM_ERROR_INVALID_POINTER;
    PmContext *c = &context->c;
    if (c->in_scene) return SCE_GXM_ERROR_WITHIN_SCENE;
    c->vp = NULL;
    c->fp = NULL;
    memset(c->streams, 0, sizeof c->streams);
    memset(c->ftex, 0, sizeof c->ftex);
    memset(c->vtex, 0, sizeof c->vtex);
    memset(c->ftex_set, 0, sizeof c->ftex_set);
    memset(c->vtex_set, 0, sizeof c->vtex_set);
    memset(c->ubuf, 0, sizeof c->ubuf);
    memset(c->ubuf_dirty, 0, sizeof c->ubuf_dirty);
    c->rt = rt;
    c->has_depth = depthStencil != NULL;
    if (depthStencil) c->ds = *depthStencil;
    else memset(&c->ds, 0, sizeof c->ds);
    c->has_color = colorSurface != NULL;
    if (colorSurface) c->cs = *colorSurface;
    else memset(&c->cs, 0, sizeof c->cs);
    c->has_sync = fragmentSyncObject != NULL;
    c->surface = colorSurface ? pm_surface_for_color(colorSurface, rt) : NULL;
    if (c->surface) {
        pm_surface_begin_scene(c->surface, &c->cs, depthStencil, &c->origin_x, &c->origin_y, &c->surf_w, &c->surf_h);
        c->full_w = (int)pm_surface_tex_w(c->surface);
        c->full_h = (int)pm_surface_tex_h(c->surface);
    } else {
        c->origin_x = c->origin_y = 0;
        c->surf_w = colorSurface ? (int)colorSurface->width : (rt ? rt->width : 0);
        c->surf_h = colorSurface ? (int)colorSurface->height : (rt ? rt->height : 0);
        c->full_w = c->surf_w;
        c->full_h = c->surf_h;
    }
    c->in_scene = 1;
    s_scene_depth++;
    pm_gl_invalidate();
    GLuint fbo = c->surface ? pm_surface_fbo(c->surface) : 0;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    G.fbo = fbo;
    if (c->surface && c->has_depth) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(c->origin_x, c->origin_y, c->surf_w > 0 ? c->surf_w : 1, c->surf_h > 0 ? c->surf_h : 1);
        glDepthMask(GL_TRUE);
        glStencilMask(0xFF);
        glClearDepthf(c->ds.background_depth);
        glClearStencil((GLint)c->ds.background_stencil);
        glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        pm_gl_invalidate();
        G.fbo = fbo;
    }
    return 0;
}

int sceGxmEndScene(SceGxmContext *context, const SceGxmNotification *vertexNotification, const SceGxmNotification *fragmentNotification)
{
    if (!context) return SCE_GXM_ERROR_INVALID_POINTER;
    PmContext *c = &context->c;
    if (!c->in_scene) return SCE_GXM_ERROR_NOT_WITHIN_SCENE;
    if (c->surface) {
        if (c->has_sync) pm_surface_readback_color(c->surface, &c->cs);
        if (c->has_depth && c->ds.force_store) pm_surface_readback_depth(c->surface, &c->cs, &c->ds);
        else if (c->has_depth) pm_surface_discard_depth(c->surface); /* TBR: don't write depth tiles out */
    }
    if (vertexNotification && vertexNotification->address) *vertexNotification->address = vertexNotification->value;
    if (fragmentNotification && fragmentNotification->address) *fragmentNotification->address = fragmentNotification->value;
    c->in_scene = 0;
    if (s_scene_depth > 0) s_scene_depth--;
    return 0;
}

/* ---- transfers (CPU memory copies; display buffers are read back at EndScene) ------------------- */
int sceGxmTransferCopy(uint32_t width, uint32_t height, uint32_t colorKeyValue, uint32_t colorKeyMask,
                       SceGxmTransferColorKeyMode colorKeyMode, SceGxmTransferFormat srcFormat, SceGxmTransferType srcType,
                       const void *srcAddress, uint32_t srcX, uint32_t srcY, int32_t srcStride, SceGxmTransferFormat destFormat,
                       SceGxmTransferType destType, void *destAddress, uint32_t destX, uint32_t destY, int32_t destStride,
                       SceGxmSyncObject *syncObject, uint32_t syncFlags, const SceGxmNotification *notification)
{
    (void)colorKeyValue; (void)colorKeyMask; (void)colorKeyMode; (void)srcFormat; (void)srcType; (void)srcStride;
    (void)destFormat; (void)destType; (void)syncObject; (void)syncFlags;
    if (!srcAddress || !destAddress) return SCE_GXM_ERROR_INVALID_POINTER;
    const u8 *s = (const u8 *)srcAddress + (size_t)srcY * (size_t)srcStride + (size_t)srcX * 4u;
    u8 *d = (u8 *)destAddress + (size_t)destY * (size_t)destStride + (size_t)destX * 4u;
    for (u32 y = 0; y < height; y++) memcpy(d + (size_t)y * (size_t)destStride, s + (size_t)y * (size_t)srcStride, (size_t)width * 4u);
    pm_mem_written(destAddress, (u32)((size_t)destStride * (destY + height) + (size_t)destX * 4u));
    if (notification && notification->address) *notification->address = notification->value;
    return 0;
}

int sceGxmTransferDownscale(SceGxmTransferFormat srcFormat, const void *srcAddress, unsigned int srcX, unsigned int srcY,
                            unsigned int srcWidth, unsigned int srcHeight, int srcStride, SceGxmTransferFormat destFormat,
                            void *destAddress, unsigned int destX, unsigned int destY, int destStride,
                            SceGxmSyncObject *syncObject, unsigned int syncFlags, const SceGxmNotification *notification)
{
    (void)srcFormat; (void)destFormat; (void)syncObject; (void)syncFlags;
    if (!srcAddress || !destAddress || !srcWidth || !srcHeight) return SCE_GXM_ERROR_INVALID_POINTER;
    const unsigned int dw = srcWidth / 2u, dh = srcHeight / 2u;
    const u8 *s = (const u8 *)srcAddress + (size_t)srcY * (size_t)srcStride + (size_t)srcX * 4u;
    u8 *d = (u8 *)destAddress + (size_t)destY * (size_t)destStride + (size_t)destX * 4u;
    if (!dw || !dh) return 0;
    for (unsigned int y = 0; y < dh; y++) {
        const u8 *r0 = s + (size_t)(y * 2u) * (size_t)srcStride;
        const u8 *r1 = s + (size_t)(y * 2u + 1u) * (size_t)srcStride;
        u8 *o = d + (size_t)y * (size_t)destStride;
        for (unsigned int x = 0; x < dw; x++) {
            const u8 *p00 = r0 + (size_t)(x * 2u) * 4u, *p01 = p00 + 4u;
            const u8 *p10 = r1 + (size_t)(x * 2u) * 4u, *p11 = p10 + 4u;
            for (int ch = 0; ch < 4; ch++) o[x * 4u + (unsigned)ch] = (u8)((p00[ch] + p01[ch] + p10[ch] + p11[ch] + 2) >> 2);
        }
    }
    pm_mem_written(destAddress, (u32)((size_t)destStride * (destY + dh) + (size_t)destX * 4u));
    if (notification && notification->address) *notification->address = notification->value;
    return 0;
}
int sceGxmTransferFinish(void) { return 0; }

/* ---- display ----------------------------------------------------------------------------------- */
static SceDisplayFrameBuf s_cur_fb;
static int s_cur_fb_valid;
static u32 s_vcount;

int sceDisplaySetFrameBuf(const SceDisplayFrameBuf *p, SceDisplaySetBufSync sync)
{
    (void)sync;
    if (!p || !p->base) return -1;
    s_cur_fb = *p;
    s_cur_fb_valid = 1;
    pm_present_surface(p->base, (int)p->width, (int)p->height, (int)p->pitch, 1);
    if (osk_pm_get_fps_cap() > 0) {
        osk_pm_wait_frame(0);
        s_vcount++;
    }
    return 0;
}
int sceDisplayWaitSetFrameBufMulti(SceUInt32 vcount)
{
    if (osk_pm_get_fps_cap() > 0) return 0;
    if (vcount) {
        osk_pm_wait_frame(vcount);
        s_vcount += vcount;
    }
    return 0;
}
int sceDisplayGetVcount(void) { return (int)s_vcount; }

/* ---- diagnostic/profiling hooks used by gfx_gxm.c under OSK_PORTMASTER -------------------------- */
void gfx_pm_track_mem(void *ptr, u32 size) { pm_track_mem(ptr, size, 0); }
void gfx_pm_untrack_mem(const void *ptr, u32 size) { pm_untrack_mem(ptr, size); }
void gfx_pm_mark_dynamic(void *ptr, u32 size) { pm_mark_dynamic(ptr, size); }
void gfx_pm_mem_written(const void *ptr, u32 size) { pm_mem_written(ptr, size); }
void gfx_pm_mem_freed(const void *ptr, u32 size) { pm_memory_freed(ptr, size); }
void gfx_pm_texture_dirty(const void *ptr, u32 size) { pm_texture_dirty_range(ptr, size); }
void gfx_pm_begin_frame(void) { pm_begin_frame(); }
void gfx_pm_set_video_size(u32 w, u32 h) { (void)w; (void)h; }
