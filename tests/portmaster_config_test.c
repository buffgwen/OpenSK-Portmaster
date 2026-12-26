/* PortMaster config (engine/app/portmaster/portmaster_config.c): defaults, parsing/clamps,
 * internal aspect derivation, FPS-to-pacing mapping, draw distance and save round-trip. */
#include "app/portmaster/portmaster_config.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "core_check.h"

static int feq(f32 a, f32 b) { return fabsf(a - b) < 1e-4f; }

static void write_cfg(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    CHECK(f != NULL);
    fputs(text, f);
    fclose(f);
}

int main(void) {
    const char *path = "portmaster_config_test.cfg";
    OskPmConfig c;
    OskQuality q;

    /* defaults: 640x480, auto aspect, 30 fps, draw distance 1, shadows on, m2 */
    osk_pm_config_defaults(&c);
    CHECK(c.render_w == 640 && c.render_h == 480 && c.fps == 30 && c.aspect_mode == OSK_PM_ASPECT_AUTO);
    CHECK(feq(c.draw_distance, 1.f) && c.shadows == 1 && c.shadow_quality == 2 && feq(c.deadzone, 0.2f) && feq(c.fov, 0.f));
    CHECK(c.profile == OSK_QUALITY_M2);
    CHECK(feq(osk_pm_config_internal_aspect(&c), 4.f / 3.f));
    /* absent file: returns 0, config untouched */
    remove(path);
    CHECK(osk_pm_config_load(&c, path) == 0 && c.render_w == 640 && c.fps == 30);

    /* a full config file */
    write_cfg(path,
              "# comment\n"
              "resolution=1280x720\naspect=auto\nfps=60\ndraw_distance=2.5\nshadows=off\n"
              "shadow_quality=1\ndeadzone=0.35\nfov=75\nprofile=m3\n");
    CHECK(osk_pm_config_load(&c, path) == 1);
    CHECK(c.render_w == 1280 && c.render_h == 720 && c.fps == 60 && c.shadows == 0 && c.shadow_quality == 1);
    CHECK(feq(c.deadzone, 0.35f) && feq(c.fov, 75.f) && c.profile == OSK_QUALITY_M3);
    CHECK(feq(osk_pm_config_internal_aspect(&c), 16.f / 9.f));
    osk_pm_config_apply_quality(&c, &q);
    CHECK(q.render_w == 1280 && q.render_h == 720 && q.vblank_interval == 1 && feq(q.frame_dt, 1.f / 60.f));
    CHECK(feq(q.drawdist_mult, 2.5f));

    /* FPS target mapping (S-005): 30->vblank2, 20->3, 15->4, 40->pacing40, other->platform cap */
    const struct { u32 fps; int vblank; int pacing40; } kFps[] = {
        {60, 1, 0}, {30, 2, 0}, {20, 3, 0}, {15, 4, 0}, {40, 1, 1}, {24, 0, 0}, {10, 0, 0}};
    osk_pm_config_defaults(&c);
    for (u32 i = 0; i < sizeof kFps / sizeof kFps[0]; i++) {
        c.fps = kFps[i].fps;
        osk_pm_config_apply_quality(&c, &q);
        CHECK(q.vblank_interval == kFps[i].vblank);
        CHECK((q.pacing == OSK_QUALITY_PACING_40) == kFps[i].pacing40);
        CHECK(feq(q.frame_dt, 1.f / (f32)kFps[i].fps) && feq(q.frame_budget_ms, 1000.f / (f32)kFps[i].fps));
    }

    /* fixed aspect overrides the render aspect internally; stretch does not */
    write_cfg(path, "resolution=1280x720\naspect=4:3\n");
    CHECK(osk_pm_config_load(&c, path) == 1 && c.aspect_mode == OSK_PM_ASPECT_FIXED);
    CHECK(feq(osk_pm_config_internal_aspect(&c), 4.f / 3.f));
    write_cfg(path, "resolution=1280x720\naspect=stretch\n");
    CHECK(osk_pm_config_load(&c, path) == 1 && c.aspect_mode == OSK_PM_ASPECT_STRETCH);
    CHECK(feq(osk_pm_config_internal_aspect(&c), 16.f / 9.f));

    /* supported PortMaster sizes accepted; unsupported ignored; numeric clamps */
    write_cfg(path, "resolution=800x600\nfps=500\ndraw_distance=99\ndeadzone=-1\nprofile=bogus\n");
    CHECK(osk_pm_config_load(&c, path) == 1);
    CHECK(c.render_w == 800 && c.render_h == 600 && c.fps == 60 && feq(c.draw_distance, 10.f) && feq(c.deadzone, 0.f));
    CHECK(c.profile == OSK_QUALITY_M2); /* bogus profile keeps the default */
    write_cfg(path, "resolution=1234x567\n");
    CHECK(osk_pm_config_load(&c, path) == 1 && c.render_w == 640 && c.render_h == 480);

    /* save round-trip (auto aspect form) */
    osk_pm_config_defaults(&c);
    c.render_w = 800, c.render_h = 600, c.fps = 20;
    CHECK(osk_pm_config_save(&c, path) == 0);
    OskPmConfig d;
    osk_pm_config_defaults(&d);
    CHECK(osk_pm_config_load(&d, path) == 1);
    CHECK(d.render_w == 800 && d.render_h == 600 && d.fps == 20 && d.aspect_mode == OSK_PM_ASPECT_AUTO);
    remove(path);
    printf("portmaster_config_test: ok\n");
    return 0;
}
