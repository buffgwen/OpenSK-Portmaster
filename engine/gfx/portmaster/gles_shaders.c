/* PortMaster GLES shader bridge: parses the generated program reflection table
 * (engine/shaders/portmaster/gen_gles.py -> osk_pm_program_table[]) and the matching GLSL sources
 * (osk_pm_glsl_sources[]), exposes the SceGxmProgram reflection API over it and lazily compiles /
 * links GLES 3 programs for (vertex, fragment) pairs. */
#include "gles_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char *const osk_pm_program_table[];
typedef struct OskPmGlsl {
    const char *name;
    const char *src;
} OskPmGlsl;
extern const OskPmGlsl osk_pm_glsl_sources[];

#define PM_MAX_PROGRAMS 1200
static SceGxmProgram s_prog[PM_MAX_PROGRAMS];
static u32 s_nprog;
static OskShaderBlob s_blobs[PM_MAX_PROGRAMS + 1];
static int s_init;
static u32 s_nsrc;

static char *name_dup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = (char *)malloc(n);
    if (d) memcpy(d, s, n);
    return d;
}

static SceGxmParameterType type_from_name(const char *s)
{
    if (!strcmp(s, "f32")) return SCE_GXM_PARAMETER_TYPE_F32;
    if (!strcmp(s, "f16")) return SCE_GXM_PARAMETER_TYPE_F16;
    if (!strcmp(s, "c10")) return SCE_GXM_PARAMETER_TYPE_C10;
    if (!strcmp(s, "u32")) return SCE_GXM_PARAMETER_TYPE_U32;
    if (!strcmp(s, "s32")) return SCE_GXM_PARAMETER_TYPE_S32;
    if (!strcmp(s, "u16")) return SCE_GXM_PARAMETER_TYPE_U16;
    if (!strcmp(s, "s16")) return SCE_GXM_PARAMETER_TYPE_S16;
    if (!strcmp(s, "u8")) return SCE_GXM_PARAMETER_TYPE_U8;
    if (!strcmp(s, "s8")) return SCE_GXM_PARAMETER_TYPE_S8;
    return SCE_GXM_PARAMETER_TYPE_AGGREGATE;
}

void pm_shaders_init(void)
{
    if (s_init) return;
    s_init = 1;
    u32 nsrc = 0;
    while (osk_pm_glsl_sources[nsrc].name) nsrc++;
    s_nsrc = nsrc;
    SceGxmProgram *p = NULL;
    for (u32 li = 0; osk_pm_program_table[li]; li++) {
        const char *l = osk_pm_program_table[li];
        if (!*l || *l == '#') continue;
        char nm[96], text[32], stage = 0;
        unsigned a = 0, b = 0, c = 0, d = 0, e = 0, f = 0, g = 0;
        unsigned long long rows = 0;
        if (sscanf(l, "program %95s %c bytes=%u default=%u discard=%u", nm, &stage, &a, &b, &c) == 5) {
            if (s_nprog >= PM_MAX_PROGRAMS) {
                PM_LOGE("program table overflow");
                continue;
            }
            p = &s_prog[s_nprog];
            memset(p, 0, sizeof *p);
            memcpy(p->magic, "PMGX", 4);
            p->name = name_dup(nm);
            p->fragment = stage == 'f';
            p->bytes = 64; /* synthetic blob size, kept equal to osk_shader_blob's size */
            p->default_words = (u16)b;
            p->discard = (u8)(c != 0);
            p->nparams = 0;
            s_blobs[s_nprog].name = p->name;
            s_blobs[s_nprog].data = p;
            s_blobs[s_nprog].size = p->bytes;
            s_nprog++;
        } else if (!p) {
            continue;
        } else if (sscanf(l, "attr %95s reg=%u comps=%u", nm, &a, &b) == 3) {
            if (p->nparams >= PM_MAX_PARAMS) continue;
            SceGxmProgramParameter *q = &p->param[p->nparams++];
            memset(q, 0, sizeof *q);
            q->name = name_dup(nm);
            q->category = SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE;
            q->resource = (u16)a;
            q->comps = (u8)b;
            q->array = 1;
            /* location = index among this vertex program's attributes */
            u32 ai = 0;
            for (u32 k = 0; k < p->nparams - 1; k++)
                if (p->param[k].category == SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE) ai++;
            q->attr_index = (u8)ai;
        } else if (sscanf(l, "uniform %95s buffer=%u offset=%u type=%31s comps=%u array=%u rows=%llx", nm, &a, &b, text, &c,
                          &d, &rows) == 7) {
            if (p->nparams >= PM_MAX_PARAMS) continue;
            SceGxmProgramParameter *q = &p->param[p->nparams++];
            memset(q, 0, sizeof *q);
            q->name = name_dup(nm);
            q->category = SCE_GXM_PARAMETER_CATEGORY_UNIFORM;
            q->buffer = (u8)a;
            q->resource = (u16)b;
            q->type = (u8)type_from_name(text);
            q->comps = (u8)c;
            q->array = (u16)(d ? d : 1);
            q->rows = (u32)rows;
            if (a < 2u) p->uses_ub_mask |= 1u << a;
        } else if (sscanf(l, "sampler %95s unit=%u cube=%u", nm, &a, &b) == 3) {
            if (p->nparams >= PM_MAX_PARAMS) continue;
            SceGxmProgramParameter *q = &p->param[p->nparams++];
            memset(q, 0, sizeof *q);
            q->name = name_dup(nm);
            q->category = SCE_GXM_PARAMETER_CATEGORY_SAMPLER;
            q->resource = (u16)a;
            q->cube = (u8)(b != 0);
            q->array = 1;
        }
        /* out/in varying lines need no storage */
        (void)e; (void)f; (void)g;
    }
    s_blobs[s_nprog].name = NULL;
    s_blobs[s_nprog].data = NULL;
    s_blobs[s_nprog].size = 0;
}

static SceGxmProgram *find_program(const char *name)
{
    pm_shaders_init();
    u32 lo = 0, hi = s_nprog;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        int c = strcmp(s_prog[mid].name, name);
        if (c == 0) return &s_prog[mid];
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    /* table is sorted; fall back to a linear scan just in case */
    for (u32 i = 0; i < s_nprog; i++)
        if (!strcmp(s_prog[i].name, name)) return &s_prog[i];
    return NULL;
}

const char *pm_program_glsl(const char *name)
{
    if (!name) return NULL;
    u32 lo = 0, hi = s_nsrc;
    while (lo < hi) {
        u32 mid = (lo + hi) >> 1;
        int c = strcmp(osk_pm_glsl_sources[mid].name, name);
        if (c == 0) return osk_pm_glsl_sources[mid].src;
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    for (u32 i = 0; i < s_nsrc; i++)
        if (!strcmp(osk_pm_glsl_sources[i].name, name)) return osk_pm_glsl_sources[i].src;
    return NULL;
}

const void *osk_shader_blob(const char *name, u32 *size)
{
    SceGxmProgram *p = find_program(name);
    if (!p) {
        if (size) *size = 0;
        return NULL;
    }
    if (size) *size = p->bytes;
    return p;
}

const OskShaderBlob *osk_shader_blobs(u32 *count)
{
    pm_shaders_init();
    if (count) *count = s_nprog;
    return s_blobs;
}

/* ---- reflection API ---------------------------------------------------------------------------- */

int sceGxmProgramCheck(const SceGxmProgram *p)
{
    if (!p) return SCE_GXM_ERROR_INVALID_POINTER;
    return memcmp(p->magic, "PMGX", 4) ? SCE_GXM_ERROR_INVALID_VALUE : 0;
}
unsigned int sceGxmProgramGetSize(const SceGxmProgram *p) { return p ? p->bytes : 0; }
SceBool sceGxmProgramIsDiscardUsed(const SceGxmProgram *p) { return p ? p->discard : 0; }
unsigned int sceGxmProgramGetDefaultUniformBufferSize(const SceGxmProgram *p) { return p ? (unsigned)p->default_words * 4u : 0; }
unsigned int sceGxmProgramGetParameterCount(const SceGxmProgram *p) { return p ? p->nparams : 0; }
const SceGxmProgramParameter *sceGxmProgramGetParameter(const SceGxmProgram *p, unsigned int i)
{
    return p && i < p->nparams ? &p->param[i] : NULL;
}
const SceGxmProgramParameter *sceGxmProgramFindParameterByName(const SceGxmProgram *p, const char *name)
{
    if (!p || !name) return NULL;
    for (u32 i = 0; i < p->nparams; i++)
        if (!strcmp(p->param[i].name, name)) return &p->param[i];
    return NULL;
}
SceGxmParameterCategory sceGxmProgramParameterGetCategory(const SceGxmProgramParameter *q)
{
    return (SceGxmParameterCategory)q->category;
}
const char *sceGxmProgramParameterGetName(const SceGxmProgramParameter *q) { return q->name; }
SceGxmParameterType sceGxmProgramParameterGetType(const SceGxmProgramParameter *q) { return (SceGxmParameterType)q->type; }
unsigned int sceGxmProgramParameterGetComponentCount(const SceGxmProgramParameter *q) { return q->comps; }
unsigned int sceGxmProgramParameterGetArraySize(const SceGxmProgramParameter *q) { return q->array; }
unsigned int sceGxmProgramParameterGetResourceIndex(const SceGxmProgramParameter *q) { return q->resource; }
unsigned int sceGxmProgramParameterGetContainerIndex(const SceGxmProgramParameter *q) { return q->buffer; }
SceBool sceGxmProgramParameterIsSamplerCube(const SceGxmProgramParameter *q) { return q->cube; }

f32 pm_half_to_float(u16 h)
{
    const u32 sign = (u32)(h & 0x8000u) << 16;
    const u32 exp = (h >> 10) & 0x1Fu;
    const u32 man = h & 0x3FFu;
    u32 bits;
    if (exp == 0) {
        if (!man) bits = sign;
        else {
            u32 e = 127 - 14;
            u32 m = man;
            while (!(m & 0x400u)) { m <<= 1; e--; }
            m &= 0x3FFu;
            bits = sign | (e << 23) | (m << 13);
        }
    } else if (exp == 31) {
        bits = sign | 0x7F800000u | (man << 13);
    } else {
        bits = sign | ((exp - 15 + 127) << 23) | (man << 13);
    }
    f32 out;
    memcpy(&out, &bits, sizeof out);
    return out;
}

int sceGxmSetUniformDataF(void *buffer, const SceGxmProgramParameter *q, unsigned int componentOffset,
                         unsigned int componentCount, const float *v)
{
    if (!buffer || !q || !v) return SCE_GXM_ERROR_INVALID_POINTER;
    if (componentOffset + componentCount > (u32)q->comps * q->array) return SCE_GXM_ERROR_INVALID_VALUE;
    u8 *d = (u8 *)buffer + (u32)q->resource * 4u;
    for (u32 i = 0; i < componentCount; i++) {
        const u32 k = componentOffset + i;
        if (q->type == SCE_GXM_PARAMETER_TYPE_F32) {
            memcpy(d + k * 4u, &v[i], 4);
        } else if (q->type == SCE_GXM_PARAMETER_TYPE_F16) {
            u32 f;
            memcpy(&f, &v[i], 4);
            const u32 s = (f >> 16) & 0x8000u;
            const u32 e = (f >> 23) & 0xFFu;
            u16 h;
            if (e == 0xFF) h = (u16)(s | 0x7C00u | ((f & 0x7FFFFFu) ? 0x200u : 0u));
            else if (e > 142) h = (u16)(s | 0x7C00u);
            else if (e < 113) h = (u16)s;
            else h = (u16)(s | ((e - 112u) << 10) | ((f >> 13) & 0x3FFu));
            memcpy(d + k * 2u, &h, 2);
        }
    }
    return 0;
}

/* ---- GL shader compilation / linking ----------------------------------------------------------- */

/* Lax compilation (S-012): the fast path most GPUs want. The vertex stage keeps highp compute
 * (world positions) but its varyings go out mediump; the fragment stage defaults to mediump
 * float. Both stages must agree on varying precision to link, hence the pair is always compiled
 * in one mode. Strict mode is the generated source unchanged (all highp). Returns a malloc'd
 * copy for the lax variant, NULL for strict (use the baked source as-is). */
static char *pm_lax_source(const char *src, int fragment)
{
    const size_t len = strlen(src);
    size_t extra = fragment && strstr(src, "precision highp float;") ? 2u : 0u;
    for (const char *p = src; *p;) {
        const char *eol = strchr(p, '\n');
        size_t ll = eol ? (size_t)(eol - p) : strlen(p);
        if ((ll > 4 && !strncmp(p, "out ", 4) && memmem(p, ll, " osk_v_", 7)) ||
            (ll > 3 && !strncmp(p, "in ", 3) && memmem(p, ll, " osk_v_", 7)))
            extra += 8u; /* "mediump " */
        p = eol ? eol + 1 : p + ll;
    }
    char *out = (char *)malloc(len + extra + 1);
    if (!out) return NULL;
    char *d = out;
    for (const char *p = src; *p;) {
        const char *eol = strchr(p, '\n');
        size_t ll = eol ? (size_t)(eol - p) : strlen(p);
        if (fragment && ll >= 22 && !strncmp(p, "precision highp float;", 22)) {
            memcpy(d, "precision mediump float;", 24);
            d += 24;
            memcpy(d, p + 22, ll - 22);
            d += ll - 22;
        } else if (ll > 4 && !strncmp(p, "out ", 4) && memmem(p, ll, " osk_v_", 7)) {
            memcpy(d, "out mediump ", 12);
            d += 12;
            memcpy(d, p + 4, ll - 4);
            d += ll - 4;
        } else if (ll > 3 && !strncmp(p, "in ", 3) && memmem(p, ll, " osk_v_", 7)) {
            memcpy(d, "in mediump ", 11);
            d += 11;
            memcpy(d, p + 3, ll - 3);
            d += ll - 3;
        } else {
            memcpy(d, p, ll);
            d += ll;
        }
        if (eol) *d++ = '\n';
        p = eol ? eol + 1 : p + ll;
    }
    *d = 0;
    return out;
}

static int pm_shader_strict_only(void)
{
    static int v = -1;
    if (v < 0) v = getenv("OSK_PM_SHADER_STRICT") ? 1 : 0;
    return v;
}

GLuint pm_shader_stage(const SceGxmProgram *p, int strict)
{
    const int mode = strict ? 1 : 0;
    if (!p || p->compile_failed[mode]) return 0;
    if (p->gl_shader[mode]) return p->gl_shader[mode];
    const char *src = pm_program_glsl(p->name);
    if (!src) {
        PM_LOGE("no GLSL source for program '%s'", p->name);
        ((SceGxmProgram *)p)->compile_failed[mode] = 1;
        return 0;
    }
    char *lax = NULL;
    if (!strict) {
        lax = pm_lax_source(src, p->fragment);
        if (!lax) {
            ((SceGxmProgram *)p)->compile_failed[mode] = 1;
            return 0;
        }
        src = lax;
    }
    GLuint sh = glCreateShader(p->fragment ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
    if (!sh) {
        PM_LOGE("glCreateShader failed for '%s'", p->name);
        ((SceGxmProgram *)p)->compile_failed[mode] = 1;
        free(lax);
        return 0;
    }
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    free(lax); /* glShaderSource copies the string */
    if (!ok) {
        char log[1024];
        GLsizei n = 0;
        glGetShaderInfoLog(sh, sizeof log - 1, &n, log);
        log[n < (GLsizei)sizeof log ? n : (GLsizei)sizeof log - 1] = 0;
        PM_LOGE("GLSL %s compile failed for %s '%s': %s", strict ? "strict" : "lax", p->fragment ? "fragment" : "vertex", p->name, log);
        glDeleteShader(sh);
        ((SceGxmProgram *)p)->compile_failed[mode] = 1;
        return 0;
    }
    ((SceGxmProgram *)p)->gl_shader[mode] = sh;
    return sh;
}

#define PM_LINK_HASH 16384u
static PmLinkedProgram *s_link_tab[PM_LINK_HASH];

static u32 link_hash(const void *a, const void *b)
{
    u64 x = ((u64)(uintptr_t)a >> 3) * 0x9E3779B97F4A7C15ull ^ ((u64)(uintptr_t)b >> 3) * 0xC2B2AE3D27D4EB4Full;
    x ^= x >> 29;
    return (u32)x & (PM_LINK_HASH - 1u);
}

PmLinkedProgram *pm_link_program(const SceGxmProgram *vs, const SceGxmProgram *fs)
{
    if (!vs || !fs) return NULL;
    u32 h = link_hash(vs, fs);
    for (u32 n = 0; n < PM_LINK_HASH; n++) {
        u32 i = (h + n) & (PM_LINK_HASH - 1u);
        PmLinkedProgram *l = s_link_tab[i];
        if (!l) {
            l = (PmLinkedProgram *)calloc(1, sizeof *l);
            if (!l) return NULL;
            l->vs = vs;
            l->fs = fs;
            for (u32 k = 0; k < PM_MAX_PARAMS; k++) l->vdef_loc[k] = l->fdef_loc[k] = -1;
            /* lax first (fast path); this specific pair falls back to strict on any failure */
            const int attempts = pm_shader_strict_only() ? 1 : 2;
            for (int attempt = 0; attempt < attempts && !l->gl_prog; attempt++) {
                const int strict = pm_shader_strict_only() ? 1 : attempt;
                GLuint vsh = pm_shader_stage(vs, strict), fsh = pm_shader_stage(fs, strict);
                GLuint prog = (vsh && fsh) ? glCreateProgram() : 0;
                if (!prog) continue;
                glAttachShader(prog, vsh);
                glAttachShader(prog, fsh);
                for (u32 k = 0; k < vs->nparams; k++) {
                    const SceGxmProgramParameter *q = &vs->param[k];
                    if (q->category == SCE_GXM_PARAMETER_CATEGORY_ATTRIBUTE)
                        glBindAttribLocation(prog, q->attr_index, q->name);
                }
                glLinkProgram(prog);
                GLint ok = 0;
                glGetProgramiv(prog, GL_LINK_STATUS, &ok);
                if (!ok) {
                    char log[1024];
                    GLsizei len = 0;
                    glGetProgramInfoLog(prog, sizeof log - 1, &len, log);
                    log[len < (GLsizei)sizeof log ? len : (GLsizei)sizeof log - 1] = 0;
                    PM_LOGE("GLSL %s link failed for %s + %s: %s", strict ? "strict" : "lax", vs->name, fs->name, log);
                    glDeleteProgram(prog);
                    continue;
                }
                l->gl_prog = prog;
                l->strict = (u8)strict;
            }
            if (!l->gl_prog) {
                l->failed = 1;
                s_link_tab[i] = l;
                return l;
            }
            {
            GLuint prog = l->gl_prog;
            glUseProgram(prog);
            GLint bi = glGetUniformBlockIndex(prog, "OskFrameBlock");
            if ((GLuint)bi != GL_INVALID_INDEX) glUniformBlockBinding(prog, (GLuint)bi, 0);
            bi = glGetUniformBlockIndex(prog, "OskMatBlock");
            if ((GLuint)bi != GL_INVALID_INDEX) glUniformBlockBinding(prog, (GLuint)bi, 1);
            for (u32 k = 0; k < vs->nparams; k++) {
                const SceGxmProgramParameter *q = &vs->param[k];
                if (q->category == SCE_GXM_PARAMETER_CATEGORY_UNIFORM && q->buffer == 14)
                    l->vdef_loc[k] = glGetUniformLocation(prog, q->name);
                else if (q->category == SCE_GXM_PARAMETER_CATEGORY_SAMPLER) {
                    GLint loc = glGetUniformLocation(prog, q->name);
                    if (loc >= 0) glUniform1i(loc, 8 + (GLint)q->resource);
                }
            }
            for (u32 k = 0; k < fs->nparams; k++) {
                const SceGxmProgramParameter *q = &fs->param[k];
                if (q->category == SCE_GXM_PARAMETER_CATEGORY_UNIFORM && q->buffer == 14)
                    l->fdef_loc[k] = glGetUniformLocation(prog, q->name);
                else if (q->category == SCE_GXM_PARAMETER_CATEGORY_SAMPLER) {
                    GLint loc = glGetUniformLocation(prog, q->name);
                    if (loc >= 0) glUniform1i(loc, (GLint)q->resource);
                }
            }
            glUseProgram(0);
            }
            s_link_tab[i] = l;
            return l;
        }
        if (l->vs == vs && l->fs == fs) return l;
    }
    return NULL;
}
