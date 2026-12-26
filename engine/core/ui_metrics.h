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
/* Effective internal aspect ratio (screen_w / screen_h) of the virtual canvas. */
f32 osk_ui_aspect(void);
/* Vertical anchor remap from an authored canvas of height `authored_h` onto the current canvas:
 * the shift grows linearly with the element centre fraction (0 at the top edge, half the height
 * delta at the centre, the full delta at the bottom edge), preserving element sizes. Returns 0
 * when the current height equals the authored height. Used by the baked HUD (authored 960x544)
 * so a 4:3 canvas (960x720) and a 16:9 canvas (960x540) share one layout code path. */
f32 osk_ui_anchor_dy(f32 authored_y_centre, f32 authored_h);

#ifdef __cplusplus
}
#endif

#endif
