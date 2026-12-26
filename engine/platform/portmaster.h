/* PortMaster (Linux handheld) platform extensions: SDL2 window / GL ES context, events, pacing. */
#ifndef OSK_PLATFORM_PORTMASTER_H
#define OSK_PLATFORM_PORTMASTER_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Creates the fullscreen SDL window and an OpenGL ES 3.0 context. 0 on success. */
int osk_pm_video_init(void);
void osk_pm_video_shutdown(void);
void osk_pm_video_swap(void);
void osk_pm_video_drawable(int *w, int *h);
/* 0 = use the render target's aspect, 1 = force aspect below, 2 = stretch to the whole screen. */
void osk_pm_set_display_aspect(int mode, f32 aspect);
int osk_pm_display_aspect_mode(void);
f32 osk_pm_display_aspect(void);

/* Pump SDL events; sets the quit flag on SDL_QUIT or SIGTERM/SIGINT. */
void osk_pm_poll_events(void);
int osk_pm_quit_requested(void);
void osk_pm_request_quit(void);

/* Target frame rate for display pacing (0 = uncapped; otherwise e.g. 30/40/60). A negative value leaves it unchanged. */
void osk_pm_set_fps_cap(int fps);
int osk_pm_get_fps_cap(void);

/* Sleep until the next frame slot. vblanks is the engine's vblank interval (0 = no vblank wait). */
void osk_pm_wait_frame(u32 vblanks);
/* Precompile all shader stages (lax) with an optional progress callback; called at startup,
 * after osk_pm_video_init and before app init, so gameplay never stalls on a first-use compile. */
void osk_pm_precompile_shaders(void (*progress)(int done, int total, void *user), void *user);
void osk_pm_prelink_pairs(void (*progress)(int done, int total, void *user), void *user);
/* True when a shader program-binary cache for this GPU/driver is on disk (see above). */
int osk_pm_shader_cache_present(void);

#ifdef __cplusplus
}
#endif

#endif
