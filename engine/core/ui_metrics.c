#include "core/ui_metrics.h"

static f32 s_ui_w = 960.f, s_ui_h = 544.f;

void osk_ui_set_screen_size(f32 w, f32 h)
{
    if (w > 16.f && h > 16.f) {
        s_ui_w = w;
        s_ui_h = h;
    }
}
f32 osk_ui_screen_w(void) { return s_ui_w; }
f32 osk_ui_screen_h(void) { return s_ui_h; }
f32 osk_ui_aspect(void) { return s_ui_h > 0.f ? s_ui_w / s_ui_h : 0.f; }
f32 osk_ui_anchor_dy(f32 authored_y_centre, f32 authored_h)
{
    if (!(authored_h > 0.f)) return 0.f;
    f32 t = authored_y_centre / authored_h;
    if (t < 0.f) t = 0.f;
    if (t > 1.f) t = 1.f;
    return (s_ui_h - authored_h) * t;
}
