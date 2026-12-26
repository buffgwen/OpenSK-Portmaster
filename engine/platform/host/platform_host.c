#include "platform/platform.h"
#include "platform/portmaster.h"
#include "core/log.h"
#include "core/profile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef OSK_PORTMASTER
#include <SDL.h>
#include <signal.h>
#include <time.h>

static SDL_Window *s_win;
static SDL_GLContext s_glctx;
static volatile sig_atomic_t s_quit;
static int s_fps_cap;
static int s_aspect_mode;
static f32 s_aspect;
static u64 s_next_present_us;

static void quit_signal(int sig)
{
    (void)sig;
    s_quit = 1;
}

static void sleep_us(u64 us)
{
    if (!us)
        return;
    SDL_Delay((Uint32)((us + 999u) / 1000u));
}

int osk_pm_video_init(void)
{
    if (s_win)
        return 0;
    signal(SIGTERM, quit_signal);
    signal(SIGINT, quit_signal);
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        OSK_LOGE("SDL video init failed: %s", SDL_GetError());
        return -1;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    /* ES 3.1 preferred (half-float linear filtering and texture LOD bias are core there);
     * ES 3.0 is the fallback below. OSK_PM_FORCE_ES30=1 pins 3.0 for A/B testing. */
    const int es_minor = getenv("OSK_PM_FORCE_ES30") ? 0 : 1;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, es_minor);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN_DESKTOP;
    int w = 960, h = 544;
    if (getenv("OSK_WINDOWED")) {
        flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE;
        if (getenv("OSK_WINDOW_W"))
            w = atoi(getenv("OSK_WINDOW_W"));
        if (getenv("OSK_WINDOW_H"))
            h = atoi(getenv("OSK_WINDOW_H"));
    }
    s_win = SDL_CreateWindow("OpenSK", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
    if (!s_win) {
        OSK_LOGE("SDL_CreateWindow failed: %s", SDL_GetError());
        return -1;
    }
    s_glctx = SDL_GL_CreateContext(s_win);
    if (!s_glctx && es_minor == 1) {
        OSK_LOGI("ES 3.1 context failed (%s), retrying with ES 3.0", SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        s_glctx = SDL_GL_CreateContext(s_win);
    }
    if (!s_glctx) {
        OSK_LOGE("SDL GLES3 context failed: %s", SDL_GetError());
        SDL_DestroyWindow(s_win);
        s_win = NULL;
        return -1;
    }
    SDL_GL_MakeCurrent(s_win, s_glctx);
    /* Immediate swap (no vsync) is not supported on all backends (Wayland,
     * KMS/DRM). Fall back to vsync (1) if 0 fails. */
    if (SDL_GL_SetSwapInterval(0) != 0) {
        SDL_GL_SetSwapInterval(1);
    }
    OSK_LOGI("video: backend=%s", SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "(null)");
    SDL_ShowCursor(SDL_DISABLE);
    return 0;
}

void osk_pm_video_shutdown(void)
{
    if (s_glctx) {
        SDL_GL_DeleteContext(s_glctx);
        s_glctx = NULL;
    }
    if (s_win) {
        SDL_DestroyWindow(s_win);
        s_win = NULL;
    }
}

void osk_pm_video_swap(void)
{
    if (s_win)
        SDL_GL_SwapWindow(s_win);
}

void osk_pm_video_drawable(int *w, int *h)
{
    int dw = 960, dh = 544;
    if (s_win)
        SDL_GL_GetDrawableSize(s_win, &dw, &dh);
    if (w)
        *w = dw > 0 ? dw : 1;
    if (h)
        *h = dh > 0 ? dh : 1;
}

void osk_pm_set_display_aspect(int mode, f32 aspect)
{
    s_aspect_mode = mode;
    s_aspect = aspect > 0.f ? aspect : 0.f;
}

int osk_pm_display_aspect_mode(void) { return s_aspect_mode; }
f32 osk_pm_display_aspect(void) { return s_aspect; }

void osk_pm_poll_events(void)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_QUIT)
            s_quit = 1;
    }
}

int osk_pm_quit_requested(void) { return s_quit != 0; }
void osk_pm_request_quit(void) { s_quit = 1; }
void osk_pm_set_fps_cap(int fps) { s_fps_cap = fps > 0 ? fps : 0; }
int osk_pm_get_fps_cap(void) { return s_fps_cap; }

void osk_pm_wait_frame(u32 vblanks)
{
    u64 want = 0;
    if (vblanks)
        want = (u64)vblanks * 1000000ull / 60ull;
    if (s_fps_cap) {
        const u64 cap = 1000000ull / (u64)s_fps_cap;
        if (cap > want)
            want = cap;
    }
    if (!want)
        return;
    const u64 now = osk_time_us();
    u64 target = s_next_present_us;
    if (!target || target + want * 4u < now)
        target = now;
    if (target > now)
        sleep_us(target - now);
    else
        target = now;
    s_next_present_us = target + want;
}
#endif /* OSK_PORTMASTER */

static char s_root[1024];

const char *osk_data_root(void)
{
    /* Re-read each call so tests can change $OSK_DATA. */
    const char *env = getenv("OSK_DATA");
    if (!env || !*env)
#ifdef OSK_PORTMASTER
        return "gamedata/";
#else
        return "./data/";
#endif
    size_t n = strlen(env);
    if (env[n - 1] == '/')
        return env;
    snprintf(s_root, sizeof s_root, "%s/", env);
    return s_root;
}

OskResult osk_platform_init(void)
{
    mkdir(osk_data_root(), 0777);
#ifdef OSK_PORTMASTER
    mkdir("conf", 0777);
    mkdir("conf/saves", 0777);
#endif
    return OSK_OK;
}

void osk_platform_shutdown(void) { osk_log_flush(); }

OskResult osk_platform_set_clocks(int cpu_mhz, int gpu_mhz, int bus_mhz)
{
    (void)cpu_mhz;
    (void)gpu_mhz;
    (void)bus_mhz;
    return OSK_OK;
}

void osk_platform_get_clocks(OskClocks *out) { memset(out, 0, sizeof *out); }
void osk_platform_keep_awake(void) {}
