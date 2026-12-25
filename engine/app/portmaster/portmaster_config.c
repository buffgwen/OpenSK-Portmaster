#include "app/portmaster/portmaster_config.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void trim(char *s)
{
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1])) s[--n] = 0;
}

static int eqi(const char *a, const char *b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

void osk_pm_config_defaults(OskPmConfig *c)
{
    memset(c, 0, sizeof *c);
    c->render_w = 640;
    c->render_h = 480;
    c->aspect_mode = OSK_PM_ASPECT_AUTO;
    c->aspect = 0.f;
    c->fps = 30;
    c->draw_distance = 1.0f;
    c->shadows = 1;
    c->shadow_quality = 2;
    c->deadzone = 0.20f;
    c->fov = 0.f;
    c->profile = OSK_QUALITY_M2;
}

static int parse_resolution(const char *v, u32 *w, u32 *h)
{
    unsigned a = 0, b = 0;
    if (sscanf(v, "%ux%u", &a, &b) != 2) return 0;
    if (a < 320 || b < 200 || a > 1920 || b > 1080) return 0;
    u32 sw = a, sh = b;
    osk_quality_snap_res(&sw, &sh);
    if (sw != a || sh != b) return 0;
    *w = sw;
    *h = sh;
    return 1;
}

static int parse_aspect(const char *v, int *mode, f32 *aspect)
{
    char buf[64];
    snprintf(buf, sizeof buf, "%s", v);
    trim(buf);
    if (!buf[0] || eqi(buf, "auto") || eqi(buf, "render")) {
        *mode = OSK_PM_ASPECT_AUTO;
        *aspect = 0.f;
        return 1;
    }
    if (eqi(buf, "stretch") || eqi(buf, "full") || eqi(buf, "fill")) {
        *mode = OSK_PM_ASPECT_STRETCH;
        *aspect = 0.f;
        return 1;
    }
    unsigned a = 0, b = 0;
    if (sscanf(buf, "%u:%u", &a, &b) == 2 || sscanf(buf, "%u/%u", &a, &b) == 2) {
        if (!a || !b || a > 64 || b > 64) return 0;
        *mode = OSK_PM_ASPECT_FIXED;
        *aspect = (f32)a / (f32)b;
        return 1;
    }
    char *end = NULL;
    f32 r = (f32)strtod(buf, &end);
    if (end != buf && (!*end || isspace((unsigned char)*end)) && r >= 1.0f && r <= 3.0f) {
        *mode = OSK_PM_ASPECT_FIXED;
        *aspect = r;
        return 1;
    }
    return 0;
}

static int parse_bool(const char *v, int *out)
{
    if (eqi(v, "1") || eqi(v, "on") || eqi(v, "true") || eqi(v, "yes")) { *out = 1; return 1; }
    if (eqi(v, "0") || eqi(v, "off") || eqi(v, "false") || eqi(v, "no")) { *out = 0; return 1; }
    return 0;
}

int osk_pm_config_load(OskPmConfig *c, const char *path)
{
    if (!c || !path) return -1;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    OskPmConfig cfg;
    osk_pm_config_defaults(&cfg);
    char line[512];
    while (fgets(line, sizeof line, f)) {
        char *hash = strpbrk(line, "#;");
        if (hash) *hash = 0;
        trim(line);
        if (!line[0]) continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = line, *v = eq + 1;
        trim(k);
        trim(v);
        if (eqi(k, "resolution") || eqi(k, "render_resolution")) {
            u32 w, h;
            if (parse_resolution(v, &w, &h)) cfg.render_w = w, cfg.render_h = h;
        } else if (eqi(k, "aspect")) {
            int mode; f32 asp;
            if (parse_aspect(v, &mode, &asp)) cfg.aspect_mode = mode, cfg.aspect = asp;
        } else if (eqi(k, "fps") || eqi(k, "fps_limit") || eqi(k, "frame_target")) {
            int v_i = atoi(v);
            if (v_i < 10) v_i = 10;
            if (v_i > 60) v_i = 60;
            cfg.fps = (u32)v_i;
        } else if (eqi(k, "draw_distance") || eqi(k, "drawdist")) {
            f32 d = (f32)atof(v);
            if (d < 1.f) d = 1.f;
            if (d > 10.f) d = 10.f;
            cfg.draw_distance = d;
        } else if (eqi(k, "shadows")) {
            int b;
            if (parse_bool(v, &b)) cfg.shadows = b;
        } else if (eqi(k, "shadow_quality")) {
            int q = atoi(v);
            if (q < 0) q = 0;
            if (q > 3) q = 3;
            cfg.shadow_quality = q;
        } else if (eqi(k, "deadzone")) {
            f32 d = (f32)atof(v);
            if (d < 0.f) d = 0.f;
            if (d > 0.9f) d = 0.9f;
            cfg.deadzone = d;
        } else if (eqi(k, "fov")) {
            f32 fv = (f32)atof(v);
            if (fv > 0.f && fv >= 60.f && fv <= 110.f) cfg.fov = fv;
            else cfg.fov = 0.f;
        } else if (eqi(k, "profile")) {
            if (eqi(v, "m1")) cfg.profile = OSK_QUALITY_M1;
            else if (eqi(v, "m2")) cfg.profile = OSK_QUALITY_M2;
            else if (eqi(v, "m3")) cfg.profile = OSK_QUALITY_M3;
        }
    }
    fclose(f);
    *c = cfg;
    return 1;
}

int osk_pm_config_save(const OskPmConfig *c, const char *path)
{
    if (!c || !path) return -1;
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    const char *asp = c->aspect_mode == OSK_PM_ASPECT_STRETCH ? "stretch"
                    : c->aspect_mode == OSK_PM_ASPECT_FIXED ? NULL : "auto";
    fprintf(f, "# OpenSK PortMaster configuration\n");
    fprintf(f, "resolution=%ux%u\n", (unsigned)c->render_w, (unsigned)c->render_h);
    if (asp) fprintf(f, "aspect=%s\n", asp);
    else {
        unsigned ar = (unsigned)(c->aspect * 100.f + 0.5f);
        unsigned br = 100;
        if (ar % 25u == 0 && br % 25u == 0) ar /= 25u, br /= 25u;
        fprintf(f, "aspect=%u:%u\n", ar, br);
    }
    fprintf(f, "fps=%u\n", (unsigned)c->fps);
    fprintf(f, "draw_distance=%.2f\n", (double)c->draw_distance);
    fprintf(f, "shadows=%s\n", c->shadows ? "on" : "off");
    fprintf(f, "shadow_quality=%d\n", c->shadow_quality);
    fprintf(f, "deadzone=%.2f\n", (double)c->deadzone);
    fprintf(f, "fov=%.0f\n", (double)c->fov);
    fprintf(f, "profile=%s\n", c->profile == OSK_QUALITY_M1 ? "m1" : c->profile == OSK_QUALITY_M3 ? "m3" : "m2");
    fclose(f);
    return 0;
}

f32 osk_pm_config_internal_aspect(const OskPmConfig *c)
{
    if (c->aspect_mode == OSK_PM_ASPECT_FIXED && c->aspect > 0.1f) return c->aspect;
    if (c->render_w && c->render_h) return (f32)c->render_w / (f32)c->render_h;
    return 960.f / 544.f;
}

void osk_pm_config_apply_quality(const OskPmConfig *c, OskQuality *q)
{
    osk_quality_preset(q, c->profile);
    q->render_w = c->render_w;
    q->render_h = c->render_h;
    const u32 fps = c->fps ? c->fps : 30u;
    q->frame_budget_ms = 1000.f / (f32)fps;
    q->frame_dt = 1.f / (f32)fps;
    q->pacing = OSK_QUALITY_PACING_VBLANK;
    if (fps == 40u) {
        q->pacing = OSK_QUALITY_PACING_40;
        q->vblank_interval = 1;
    } else if (fps == 60u) q->vblank_interval = 1;
    else if (fps == 30u) q->vblank_interval = 2;
    else if (fps == 20u) q->vblank_interval = 3;
    else if (fps == 15u) q->vblank_interval = 4;
    else q->vblank_interval = 0; /* paced by the platform fps cap */
    if (c->draw_distance > 0.f) osk_quality_apply_drawdist(q, c->draw_distance);
}
