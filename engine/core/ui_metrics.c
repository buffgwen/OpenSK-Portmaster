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
