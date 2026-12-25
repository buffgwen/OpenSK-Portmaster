/* PortMaster (Linux handheld) configuration: render resolution, aspect, frame target, draw distance,
 * shadows and input deadzone. Stored in conf/opensk.cfg as key=value lines. */
#ifndef OSK_APP_PORTMASTER_CONFIG_H
#define OSK_APP_PORTMASTER_CONFIG_H

#include <osk/types.h>
#include "app/quality.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OSK_PM_ASPECT_AUTO 0
#define OSK_PM_ASPECT_FIXED 1
#define OSK_PM_ASPECT_STRETCH 2

typedef struct OskPmConfig {
    u32 render_w, render_h;
    int aspect_mode;   /* OSK_PM_ASPECT_* */
    f32 aspect;        /* fixed aspect (w/h) when aspect_mode == FIXED */
    u32 fps;           /* target frames per second (10..60) */
    f32 draw_distance; /* 1.0..10.0 */
    int shadows;       /* 0/1 */
    int shadow_quality;/* 0..3 */
    f32 deadzone;      /* 0..0.9 */
    f32 fov;           /* 0 = Skyrim's / in-game setting, else degrees */
    OskQualityId profile; /* base quality profile */
} OskPmConfig;

void osk_pm_config_defaults(OskPmConfig *c);
/* Returns 1 when the file was read, 0 when absent, -1 when it could not be opened/parsed. */
int osk_pm_config_load(OskPmConfig *c, const char *path);
int osk_pm_config_save(const OskPmConfig *c, const char *path);
/* Internal (world/UI) aspect ratio implied by the configuration. */
f32 osk_pm_config_internal_aspect(const OskPmConfig *c);
/* Applies render resolution, frame target/pacing and base profile to an OskQuality. */
void osk_pm_config_apply_quality(const OskPmConfig *c, OskQuality *q);

#ifdef __cplusplus
}
#endif

#endif
