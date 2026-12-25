/* Virtual UI canvas size in pixels (960x544 for 16:9, 960x720 for 4:3, ...).
 * Kept virtual pixels square for any render aspect: the world/UI layout uses this canvas size and the
 * renderer maps it uniformly to the render target. 16:9 keeps the original 960x544 (4 px taller). */
#ifndef OSK_CORE_UI_METRICS_H
#define OSK_CORE_UI_METRICS_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

void osk_ui_set_screen_size(f32 w, f32 h);
f32 osk_ui_screen_w(void);
f32 osk_ui_screen_h(void);

#ifdef __cplusplus
}
#endif

#endif
