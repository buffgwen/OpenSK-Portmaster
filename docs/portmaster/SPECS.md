# PortMaster specs

Central record of requirements and design specs for the OpenSK PortMaster port.
Append new specs here (keep IDs stable); do not implement a pending spec just because it is listed.

Status values: `done`, `in progress`, `pending`, `blocked`.

| ID | Area | Title | Status |
|---|---|---|---|
| S-001 | Platform | OpenSK-Vita to PortMaster port | in progress |
| S-002 | Renderer | Native GLES 3.0/3.1 backend (Vulkan later) | in progress |
| S-003 | Video | Resolution, aspect ratio and adjustable render resolution | in progress |
| S-004 | HUD | HUD switches between 4:3 and 16:9 based on resolution | in progress |
| S-011 | Maintenance | Keep upstream (j-w-i/OpenSK-Vita) updates mergeable | in progress |
| S-012 | Renderer | Shader generation and adaptation across two GPUs | in progress |
| S-013 | Performance | Mali-G31 (Bifrost TBR) and 1 GB / microSD device constraints | in progress |
| S-014 | Renderer | Vulkan backend (PanVK/mesa, max API 1.3) | in progress (detection + instance/device/swapchain/render step) |
| S-005 | Performance | Configurable frame target below 60 FPS | in progress |
| S-006 | Performance | Configurable draw distance | in progress |
| S-007 | Settings | General settings and control remapping | in progress |
| S-008 | Data | PC-side conversion; user-provided converted game data only | done (workflow) |
| S-009 | Packaging | PortMaster main-package rules and deliverables | in progress |
| S-010 | Performance | Must deliver good playable performance | in progress |

## S-001 — OpenSK-Vita to PortMaster port

- Target: PortMaster (principal package), reusing the existing OpenSK engine and PC-side data
  converters.
- Architecture: SceGxm compatibility shim over GLES plus small isolated platform/config/renderer
  hooks; no game-logic rewrite.
- Platform: PortMaster host platform with SDL2 video/input/audio; render thread off
  (single-threaded GL on PortMaster).
- Game data: converted on PC with the existing converters and copied to the device by the user.
- Content rules: follow `portmaster-ai-complete-reference.md` Part 0. Never ship, fetch, link to,
  or download game data; never bypass DRM. Note: Skyrim is actively marketed / the 2011 edition is
  unlisted on Steam, so the multiverse/crew approval question must be flagged before main PortMaster
  submission.
- Do not commit or ship fake screenshots; screenshots must be real gameplay captures.
- Do not bundle SDL2/libGL/libEGL/libGLESv2; use the system SDL2 and GLES libraries.

## S-002 — Native GLES 3.0/3.1 renderer

- Native GLES 3.0/3.1 renderer first; Vulkan is a later backend.
  Detection of a Vulkan-capable device (loader instance API version clamped to 1.3, `VK_KHR_surface`/`VK_KHR_present` instance extensions) is implemented as S-014; the backend itself lands later.
- Reuse the existing `engine/gfx/vita/*.c` renderer logic on top of a SceGxm -> GLES compatibility
  shim.
- Translate all Cg shaders offline at build time to GLSL ES 3.00; reuse gxmcheck metadata for
  reflection.
- Shader/state pipeline: lazy GLSL compile/link keyed by `(vs_gxp, fs_gxp)`, default uniforms from
  CPU buffers, UBOs, sampler texture units (vertex `8+unit`, fragment `unit`).
- Textures: cache GL textures, unswizzle Morton layout per `gfx_tl_swizzle_index`, use native
  S3TC/RGTC when available and CPU decode BC1-5 to RGBA8 otherwise; share render-target-backed
  textures with descriptors (display, localmap, post/glow, shadow raw/lit/atlas); map swizzled
  shadow tile origin by Morton tile index.
- Buffers: static GPU buffers uploaded once; per-frame streams for ring/cskin/untracked data;
  instanced GXM draws map to `glDrawElementsInstanced`.
- Presentation: draw display surface with aspect-preserving letterbox/pillarbox or stretch based
  on the display aspect mode.
- Verified on desktop GLES (NVIDIA ES 3.2): all 899 generated GLSL programs compile and all 2030
  prewarmed program pairs link; swizzled texture upload/sampling, F16 render targets through the
  shadow path, and the swizzled tile origin mapping (a 16x16 tile at Morton ordinal 9 of a 64x64
  F16 texture lands at texel (32,16) with region clip honored) are covered by synthetic shim tests.
  The tile origin is now derived with `gfx_tl_swizzle_index` directly, so any tile grid works, not
  only the 4x4 shadow grid. Depth readback (`force_store`) is likewise verified: a quadrant drawn
  at depth 0.25 over a 0.5 clear reads back packed into the 32x32 tile layout with the exact
  16-bit-expanded values, tile edges included. BC1/BC4_R111 sampling is verified through both the
  native S3TC/RGTC path and the CPU decode fallback (forced with `OSK_PM_FORCE_CPU_BC=1`); the
  fallback's alpha-block decoder now reads all 48 index bits (it previously truncated to 32,
  corrupting BC3/BC4/BC5 alpha for pixels 11..15 of each block).

## S-003 — Resolution, aspect and adjustable render resolution

- Default render resolution: `640x480` (4:3).
- Supported render sizes include: `960x544`, `640x480`, `800x600`, `960x720`, `1024x768`,
  `640x360`, `854x480`, `960x540`, `1280x720`, `720x408`, `640x368`, `480x272`.
- Internal world/UI aspect comes from config `aspect` when fixed, otherwise from the render
  resolution.
- Virtual UI canvas stays square-pixel: width `960`, height `round(960 / aspect)` (16:9 ~ 544/540,
  4:3 = 720).
- Display mode (letterbox/pillarbox/stretch) is separate from internal aspect:
  `aspect=auto` follows render aspect, fixed modes use the configured ratio, `stretch` fills the
  window.
- Resolution/aspect is configurable in `conf/opensk.cfg`; see S-007 for in-game settings.
- The engine must not distort the 3D view or UI when changing aspect; FOV/aspect handling uses the
  configured internal aspect.

## S-004 — HUD 4:3 / 16:9 layout switching

- The in-game HUD must switch between a 4:3 layout and a 16:9 layout based on the selected render
  resolution / effective aspect ratio.
- The HUD must not be stretched with the framebuffer. Each mode keeps original element
  proportions (square virtual pixels) and changes layout anchors/positions to fit the active
  aspect ratio.

Expected behavior:

- **16:9** (`aspect ≈ 16/9`, e.g. `854x480`, `960x540`, `960x544`, `1280x720`): use the 16:9 HUD
  layout. The baked Skyrim HUD is authored on 960x544; keep the original top/center/bottom
  placement inside a 16:9 canvas. The 4 px difference between 540 and 544 must not clip HUD
  elements off-screen.
- **4:3** (`aspect ≈ 4/3`, e.g. `640x480`, `800x600`, `1024x768`, `960x720`): use the 4:3 HUD
  layout (virtual canvas 960x720).
  - Top elements (compass, enemy bar, location banner) stay anchored to the top.
  - Center elements (crosshair, prompts, quest notifications) stay vertically centered.
  - Bottom elements (health/magicka/stamina meters, charge meters, subtitles, bottom messages,
    "Back" hint) stay anchored to the bottom.
  - Preserve element sizes; do not vertically stretch sprites or fonts.
  - No HUD element may move outside the visible canvas.
- Other aspect ratios follow the same anchor rules between the 4:3 and 16:9 layouts where
  applicable.
- Both HUD paths must behave consistently:
  - baked HUD from `hud.osk` (`hud_art_build`, subtitles, messages, quest updates, sneak, arrow,
    location, help, "You Died");
  - fallback rect/text HUD in `hud.c` when `hud.osk` is absent.

Layout source of truth:

- Derive aspect from the effective render resolution / configured internal aspect
  (`osk_pm_config_internal_aspect`, `osk_ui_screen_w/screen_h`), not a single hardcoded height
  threshold.
- The HUD layout should update when the configured resolution/aspect changes, so a 4:3 resolution
  selects the 4:3 layout and a 16:9 resolution selects the 16:9 layout.
- Startup config (`conf/opensk.cfg` `resolution=`/`aspect=`) is the minimum path; runtime
  resolution/aspect changes should recompute the layout on the next built frame.

Acceptance checks:

- `640x480` or `800x600` renders the 4:3 HUD: compass at top, crosshair at vertical center,
  meters/subtitles at bottom, everything inside 960x720.
- `854x480`, `960x544` and `1280x720` render the 16:9 HUD: elements stay inside the visible 16:9
  canvas with no bottom clipping at 960x540 and match the original 960x544 layout.
- Same HUD state (compass + crosshair + three meters + subtitle) at 4:3 and 16:9: sizes identical,
  anchors preserved, no stretching.
- Fallback rect HUD without `hud.osk` behaves as above.
- Switching 4:3/16:9 does not require re-authoring `hud.osk` or manually selecting a HUD layout
  separate from the resolution.

Implementation notes:

- Effective aspect comes from `osk_ui_screen_w/screen_h` (set from `osk_pm_config_internal_aspect`
  at startup in `main_portmaster.c`: `960 x round(960 / aspect)`), exposed as `osk_ui_aspect()`.
  No single hardcoded height threshold: the baked HUD remap applies whenever the current canvas
  height differs from the authored 544.
- Baked HUD (`hud.osk`, authored 960x544): after building, quads/rects/texts are shifted vertically
  by `osk_ui_anchor_dy(yc, 544)` — linear in the authored centre fraction (`osk_ui_anchor_dy` in
  `engine/core/ui_metrics.c`) — so the top stays at the top, the centre (crosshair) moves to the
  new centre and the bottom (meters) moves to the new bottom, with element sizes unchanged.
  Floating quest markers are excluded (already projected in current-canvas coordinates by
  `quest_floats`), and subtitles are excluded from the generic remap because `osk_hud_subtitle`
  already anchor-shifts the block's bottom edge by the full height delta.
- Fallback rect HUD (`hud.c`): already anchored on `OSK_HUD_W/H` (compass top, crosshair/prompt/
  dead centred, bars at `OSK_HUD_H - 18`), so it follows the canvas with no change.
- Runtime changes take effect on the next built frame because the canvas size is read per build.
- Tests: `tests/hud_test.c` (`test_aspect_switch`, fallback: 720 and 540 canvases, restores 544)
  and `tests/hud_art_test.c` (subtitle bottom edge at 720/540, only when `hud.osk` is present).
  Visual check of the baked HUD at 4:3 still needs a real `hud.osk`/device capture (S-004 stays
  "in progress" until then).

## S-005 — Configurable frame target below 60 FPS

- Default target: 30 FPS.
- Configurable frame target lower than 60 FPS (`conf/opensk.cfg` `fps=`), range 10..60.
- Mapping: 60 -> vblank 1, 30 -> vblank 2, 20 -> vblank 3, 15 -> vblank 4; 40 -> pacing 40 /
  vblank 1; other values use the platform FPS cap with `vblank_interval=0`.
- Main-loop dt quantizes only when `vblank_interval > 0`.
- Covered by `tests/portmaster_config_test.c` (host): the full FPS mapping table above plus the
  dt/budget derivation.

## S-006 — Configurable draw distance

- Configurable draw distance (`draw_distance=`, range 1.0..10.0, default 1.0).
- Applied through the quality profile (`osk_quality_apply_drawdist`) and logged.
- Covered by `tests/portmaster_config_test.c` (parse, clamp to 10, `drawdist_mult` propagation) and
  the existing `test_app_quality` draw-distance scaling checks.

## S-007 — General settings and control remapping

- General settings exposed through the existing menu/settings UI where available, with PortMaster
  config (`conf/opensk.cfg`) as fallback/startup override.
- Config keys/defaults: `resolution=640x480`, `aspect=auto`, `fps=30`, `draw_distance=1.0`,
  `shadows=on`, `shadow_quality=2`, `deadzone=0.20`, `fov=0`, `profile=m2`.
- Shadow settings: `shadows=on|off`, `shadow_quality=0..3`; FOV override `fov=0` (game default) or
  60..110.
- Deadzone configurable (default 0.20).
- Control remapping must be available in-game, including for the fallback UI if the SWF UI is not
  used; settings persist in the save/settings file.
- The `conf/opensk.cfg` parser/defaults/save round-trip and the internal aspect derivation
  (fixed aspect overrides render aspect; stretch follows render) are covered by
  `tests/portmaster_config_test.c`.
- In-game access: the fallback settings list gains PortMaster rows (Resolution, Aspect, FPS
  Target, Draw Distance, Shadows) after Back; every change fires the normal options-changed
  path, whose PortMaster hook writes `conf/opensk.cfg` and applies live: render size via
  `osk_gfx_set_render_size`, internal aspect via `OskAppOptions.aspect` + UI canvas resize,
  draw distance via the now re-applicable (ratio-based) `osk_quality_apply_drawdist`, FPS via
  vblank interval + platform cap, shadows via the existing switch. Limitation: with the SWF
  menu art present, settings are drawn by the SWF-chrome path whose anchors only cover the
  original rows, so the PortMaster rows are visible in the fallback list (no menu art); the
  SWF settings page itself is unchanged.
- In-game PortMaster options menu (or equivalent accessible settings path) should let the user
  adjust resolution, aspect, FPS target, draw distance, shadows and controls.

## S-008 — User-provided game data / PC conversion workflow

- Convert Skyrim data on PC with the existing converters and copy the converted files to the
  device (expected under `gamedata/`).
- Document the conversion workflow and required converted files/paks in the package README.
- Ship no game data, fetch/link to no unofficial sources, and include no DRM bypass.

## S-009 — PortMaster packaging

- Follow `portmaster-ai-complete-reference.md` (Part 1 packaging, launcher, `port.json` v4,
  `gameinfo.xml`, README, gptokeyb2, licenses, screenshot/cover, data checks).
- Package layout (PR/submission format): `port.json`, `README.md`, `gameinfo.xml`, cover/screenshot
  only from real gameplay captures, `OpenSK.sh` launcher (capitalized, ends in `.sh`), `patches/`,
  and lowercase port folder with binary suffixed by `$DEVICE_ARCH` plus minimal bundled libs.
- Launch script: standard PortMaster boilerplate, gptokeyb2 kill-switch/control mapping as
  required, `pm_message`/`pm_show_error` for all player-facing messages, data presence check,
  restore executable bit at runtime; commit `.sh` as mode 644.
- Include `conf/opensk.cfg` default, `gamedata/PUT_SKYRIM_FILES_HERE.txt` placeholder, and
  `licenses/` (engine MIT license and third-party notices as applicable).
- Review the Skyrim / main-PortMaster approval caveat in S-001 before submission.

Implementation notes:

- Package tree lives in `packaging/portmaster/` in this repo, in PR/submission layout:
  `OpenSK.sh`, `port.json` (schema v4, `availability: "paid"`, `rtr: false`, no store link yet),
  `gameinfo.xml`, `README.md`, and the game folder `opensk/` with `conf/opensk.cfg` (defaults),
  `gamedata/PUT_SKYRIM_FILES_HERE.txt`, `licenses/` (OpenSK MIT, meshoptimizer, stb, ShadowForge
  note) and an empty `libs.aarch64/` (`.keep`). SDL2/GLES system libraries are never bundled.
- Launcher (`OpenSK.sh`, committed mode 644): standard boilerplate header, native GLES path (no
  gl4es), gptokeyb2 kill-switch-only (the game reads the pad via SDL and remaps controls in-game,
  so no `.ini` ships), data check on `gamedata/opensk_manifest.txt` with `pm_show_error` and exit 1,
  `chmod +x` on the binary, `pm_platform_helper`, then `pm_finish`. Verified by simulating the
  PortMaster environment with stubs: missing data exits 1 without launching; with a manifest the
  (fake) binary runs and gets its exec bit back.
- Still blocked before a submission zip can be cut:
  - the aarch64 binary itself (native aarch64 build in a PortMaster environment per reference
    section 3.1; verify `min_glibc` from the actual ELF, currently assumed 2.34);
  - a real 640x480 gameplay screenshot (and cover) captured on device; no fake/generated images
    (`gameinfo.xml` therefore has no `<image>` yet and `port.json` `image` is null);
  - on-device testing (launch, controls, performance, gptokeyb2/PortMaster messages);
  - the store link for the paid 2011 game and the multiverse/crew approval question in S-001.

## S-010 — Performance target

- The port should deliver good playable performance on the target handheld (measure on real
  hardware; desktop GLES tests are only a sanity check).
- Optimize shim CPU overhead: cache static index max/attribute state, avoid redundant GL calls,
  prelink shader pairs to avoid gameplay hitches, evaluate color/depth readback costs and PBO
  strategy, and profile present/UI costs.
- Keep configurable quality/resolution/FPS/draw-distance controls so the user can trade quality for
  frame rate.

## S-011 — Keep upstream updates mergeable

- Upstream is `j-w-i/OpenSK-Vita`; the fork must remain able to merge upstream changes
  (e.g. `1.1.x` updates) without heroic conflict resolution.
- Put PortMaster-specific code in fork-only locations where possible:
  `compat/portmaster/`, `engine/gfx/portmaster/`, `engine/app/portmaster/`,
  `engine/shaders/portmaster/`, `engine/platform/portmaster.h`, `docs/portmaster/`.
- Changes to shared/upstream files must be minimal, localized and behavior-preserving at upstream
  defaults (e.g. the 960x544 virtual canvas), and must not reformat upstream code. Prefer new
  helpers in fork-added files (e.g. `engine/core/ui_metrics.c`) called from small hook points in
  shared files, over spreading `#ifdef OSK_PORTMASTER` blocks through upstream logic.
- After merging upstream: re-run the host tests (at least HUD/UI/quality) and the PortMaster build
  preset, and fix conflicts in the fork's favor only where the behavior is intentionally
  PortMaster-specific.

## S-012 — Shader generation and adaptation across two GPUs

Review of the current pipeline (Skyrim is a 7th-generation title, so all of it is custom Cg):

- Build time: `engine/shaders/portmaster/gen_gles.py` transpiles every Cg shader once to a GLSL
  ES 3.00 source string (899 programs today, including the `*_over_f` alpha twins; the
  `OSK_MANY_LIGHTS` variant is off by default) and emits the gxmcheck reflection table. The GLSL
  declares `precision highp float/int` in both stages; Cg `half` maps to `float`, so the Vita's
  half-precision intent is lost.
- Runtime: the shim lazily compiles each stage once and links each `(vs, fs)` pair on first draw
  (2030 prewarmed pairs). A compile/link failure on a given driver logs and permanently marks the
  stage/pair failed; draws using it are skipped (invisible geometry), with no fallback variant.
- Context: SDL now requests OpenGL ES 3.1 first and falls back to 3.0 if creation fails
  (`OSK_PM_FORCE_ES30=1` pins 3.0). On desktop NVIDIA the driver hands back a 3.2 context either
  way; mobile EGL drivers honor the requested version more closely.
- Lax/strict compilation (implemented): the generator emits two variants per program. Lax is
  faithful to the Cg precision intent (what the author wrote as `float` stays highp in
  declarations, `half`/`fixed` runs mediump; fragment default precision is mediump and the UBO
  blocks stay highp), strict is the original all-highp source. Precision qualifiers are emitted
  only on declarations, never on casts/constructors (GLSL ES forbids them there and NVIDIA
  rejects them). By default every pair is compiled and linked lax; if either stage fails to
  compile or the pair fails to link, that specific pair falls back to strict and is cached per
  mode; `OSK_PM_SHADER_STRICT=1` forces strict everywhere for A/B testing. Verified on desktop
  GLES: all 899 stages compile in both modes and the engine's program pairs link in both modes
  (the only same-stem sweep failures are pairs the engine never uses, e.g. `post_v`+`post_f`
  instead of `post_v`+`post_mix_f`); with lax-first, zero pairs needed the strict fallback.

What already adapts per GPU:

- Color render targets: RG16F -> RGBA16F -> RGBA8 by FBO completeness (half-float color-buffer
  extensions differ per driver).
- BC textures: native S3TC/RGTC when the extensions exist, CPU decode otherwise (plus the
  `OSK_PM_FORCE_CPU_BC=1` override).
- Texture LOD bias: applied only when `EXT_texture_lod_bias` exists (core in ES 3.1).

Risks that differ between the two target GPUs (e.g. a Mali part vs an Adreno part, vendor driver
vs Panfrost):

1. Half-float linear filtering: on ES 3.0, LINEAR sampling of RG16F/RGBA16F textures requires
   `OES_texture_half_float_linear`; without it the texture is incomplete and samples black. This
   affects the shadow-moment maps. **Done:** capability is now detected (extension, or ES >= 3.1
   where it is core) and half-float descriptors fall back to NEAREST samplers without it.
2. Fragment precision/performance: `highp` everywhere is correct but expensive on Mali-class
   fragment shaders; `mediump` is roughly half-rate there but can shimmer on large UVs/world
   varyings. Adaptation (done, pending device A/B): the faithful lax variant above is the
   default base for the large majority of shaders, and strict remains the per-pair fallback for
   failures plus the `OSK_PM_SHADER_STRICT=1` pin. The Cg authors already marked the
   precision-critical varyings `float` (shadow UVs "pure float2 for hardware-iterated tex2D",
   water eye vectors that underflowed as halves), and those stay highp in lax, so the strict
   path should only be needed where a driver rejects lax or a device shows mediump artifacts
   that faithful typing did not already avoid.
3. Shader compile/link failures are driver-specific (loop unrolling of dynamic light loops,
   uniform-vector limits for default uniforms, texture fetches in vertex shaders, implicit
   derivatives in divergent branches). Adaptation (done in part): a failing pair now retries
   strict instead of disappearing, and the `PM_LOGE` lines tag the mode (`lax`/`strict`) so each
   device's log shows what actually failed. Remaining: if a pair fails in both modes on a device,
   add a targeted reduced variant (e.g. no-lights) for that pair only.
4. Startup hitches: 899 stage compiles plus up to 2030 lazy links land on first draws, and driver
   compile times vary widely. Adaptation (done): all lax stages are precompiled at startup with
   a progress bar (`main_portmaster` draws it with scissored clears; `OSK_PM_SKIP_PRECOMPILE=1`
   skips it) — 3.1 s for the 899 stages on desktop NVIDIA. Any stage still missed in gameplay
   goes through an async queue pumped 2 per frame between passes (`pm_begin_frame`): draws for
   that pair are skipped for a frame or two instead of stalling, and if more than 8 stages pile
   up the draw compiles synchronously again rather than cascading holes. Links stay lazy (they
   are an order of magnitude cheaper than compiles and spread over first uses). The progress
   bar carries a text label ("PRECOMPILING SHADERS nn% (done/total)") drawn with a small
   built-in bitmap font, since no engine assets exist yet at that point of startup.
   Shaders/pairs compiled or linked in gameplay are registered in
   `conf/shader_registry.txt` (deduped across sessions): the next session's precompile does
   registered stages first, and successfully linked programs are saved as GL program binaries
   in `conf/shadercache/` keyed by pair+mode+renderer/version/vendor. The startup precompile
   is only skipped when a probe load of a registered pair's binary actually succeeds this
   session (program-binary support is buggy on several drivers: desktop NVIDIA saves fine but
   rejects its own binaries on reload, which the probe catches and falls back to compiling;
   rejected files are deleted). Cache keys include the exact GL renderer/version/vendor
   strings, so a card moved between devices simply misses and recompiles.
5. ES 3.1: done (see Context above); half-linear and texture LOD bias are core there, and the
   capability detection still covers plain 3.0 contexts.
6. No renderer-name branching: adaptations key off queried capabilities
   (`glGetString`/extensions/`glGetShaderPrecisionFormat`), not device or CFW names, per S-011
   and the reference rules. Perf defaults (resolution/FPS/draw distance) stay user-configurable
   in `conf/opensk.cfg` rather than guessed from the GPU name.

Acceptance: on each of the two devices, the log shows zero GLSL compile/link failures during a
loading + gameplay run, shadow maps render (half-linear path), and frame times are measured with
the quality knobs from S-005/S-006.

## S-013 — Mali-G31 (Bifrost TBR) and 1 GB / microSD constraints

Target devices can be as small as a Mali-G31 (first-gen Bifrost, tile-based rendering with 16x16
tiles, single/dual pixel-quads at ~650 MHz) with 1 GB of DDR4 shared between CPU and GPU
(~700 MB typically free for the game) and game data on microSD.

Implications and adjustments:

- Bandwidth/latency dominate: external DRAM traffic is the scarce resource. Keep render passes
  long and avoid mid-pass stalls. Already true in the engine (scene = pass, pooled draws), and
  the governor/LOD/occlusion systems from the Vita tuning carry over.
  - Done: display color readback is asynchronous double-buffered PBO readback harvested at the
    next EndScene, instead of a synchronous full-frame `glReadPixels` at every EndScene with a
    sync object. The CPU consumers (eye-adaptation luma points, menu backdrop grab) tolerate
    the one-frame latency. Depth readback stays synchronous but only runs under `force_store`
    (backdrop/debug), never per frame.
  - Done: present clears only the letterbox bands (scissored) instead of the whole scanout
    surface, and nothing when the picture fills the window.
  - Done: depth attachments are discarded at EndScene (`EXT_discard_framebuffer`, when exposed)
    for surfaces whose depth is not force-stored, so tile-based drivers skip writing depth tiles
    back to DRAM at pass boundaries. Color is never discarded (surfaces are sampled later).
  - Done: when the picture fills the whole drawable, present uses a flipped
    `glBlitFramebuffer` (hardware scaler / AFBC-friendly) instead of a textured quad; verified
    byte-identical to the shader path on desktop GLES. Letterboxed presents keep the quad.
  - Done: texture unswizzle copies word-at-a-time by element size instead of a `memcpy` call
    per texel (load-time CPU on the G31's small cores is shared with the IO thread).
  - `sceGxmFinish` maps to `glFinish` but the engine only calls it at shutdown and on shadow
    quality changes, never per frame: keep it that way.
- AFBC/ASTC: the G31 driver handles AFBC opportunistically for framebuffers; intermediate
  FBO/resolve traffic is still minimized by the readback change above. ASTC transcoding of the
  BC source textures is **not** planned (encode cost per texture at load time on shared CPU);
  expect the CPU BC decode path (see S-002) on Bifrost parts without S3TC/RGTC, at 4 bytes per
  texel in DRAM, which the 640x480 default resolution and m2 profile budget for.
- Memory (~700 MB shared): engine pools were sized for Vita-class memory and stay the budget;
  the shim adds GL-side copies (textures, render targets, shader objects, 2x1.2 MB readback
  PBOs at 640x480). Watch total RSS on device; texture eviction already flows through
  `pm_memory_freed` when the engine releases pool memory. If RSS pressure shows up, the first
  knobs are render resolution and shadow quality (S-003/S-007), not cache hacks.
- Color/depth size audit (default 640x480, shadow quality 2): display RGBA8 640x480 x3 buffers
  (3.7 MB GL + matching depth renderbuffers 3.7 MB + CPU mirrors 3x3.9 MB at max-res stride),
  depth CPU mirror 3.9 MB, shadow RG16F 1024x1024 (4 B/texel) raw+lit x2 (~16 MB GL + CPU block
  mirror) plus atlas/depth renderbuffers (~8 MB), post targets ~1 MB. Formats are already the
  smallest exact fits (RGBA8 display, RG16F moments, DEPTH24_STENCIL8). Two wastes fixed:
  stale GL surfaces from previous render sizes are now evicted when a same-base surface is
  recreated at a new size (resolution cycling no longer accumulates surfaces for the process
  life), and depth renderbuffers are created lazily on first depth use instead of for every
  surface (color-only post/glow targets no longer pay for one).
- microSD: converted data (~6.5 GB) streams from the card; the engine's pak streaming/coalescing
  applies unchanged (IO thread, priority heap, read coalescing tuned on a card model at
  64 KiB gap / 512 KiB max; tune on the real card with
  `OSK_STREAM_COALESCE=gap_kib,max_kib` without rebuilding). Shim-side overhead review:
  brand-new textures are now uploaded eagerly at descriptor creation when between passes (the
  load path), instead of hitching on the first draw that binds them; surface-backed descriptors
  (display/post/shadow) skip the eager upload. The remaining per-frame shim scans are O(1)-ish
  (hash caches), and the stream bounce buffer is a single reused allocation.
- zram cushion (optional, never depended on): `OpenSK.sh` tries to enable a 512 MB zram swap
  (`/dev/zram0`, only if present and not already active) before launching and turns it off
  afterwards. Every failure path is silent and the port runs identically without it; the memory
  budget above must hold with zram absent.
- Measurement before guessing: Mali counter tooling (Streamline perf counters) on the real
  device decides further optimizations; desktop GLES numbers here are only sanity checks.
- OpenGL vendor independence: the engine queries capabilities (version/extensions), does not
  key behavior off the GL vendor name, and the host rig can run the GLES path against Mesa
  instead of the NVIDIA blob by forcing the GLX vendor (`__GLX_VENDOR_LIBRARY_NAME=mesa`)
  and software DRI (`LIBGL_ALWAYS_SOFTWARE=1`). With Mesa 26.3 the engine's ES context is
  created (ES 3.2 reported by Mesa; renderer `llvmpipe (LLVM ...)` with software forcing,
  or `zink Vulkan 1.4(...)` on this host without it). The synthetic GL tests (tile, BC,
  depth readback, async readback, program-binary cache, blit-vs-quad) pass under Mesa
  (llvmpipe), i.e. no NVIDIA-only GL usage was found. Panfrost DRI is present in the system
  (`/usr/lib/dri/panfrost_dri.so`); it cannot be exercised on this host (no Mali GPU), so
  Panfrost-specific validation stays on-device.

## S-014 — Vulkan backend (PanVK/mesa, max API 1.3)

Status: detection done; step 1 (instance + physical device + graphics queue family +
logical device + queue) done; step 2 (SDL Vulkan window + surface + swapchain + image
views) done; step 3a (render pass + framebuffers + command pool/buffers + sync
objects + a basic clear+present frame) done; the SceGxm->Vulkan renderer is pending.

- Detection: the probe dlopens the system Vulkan loader (`libvulkan.so.1`, then
  `libvulkan.so`), reads the loader instance API version via `vkEnumerateInstanceVersion`,
  clamps it to 1.3 (`VK_API_VERSION_1_3`) as the maximum the G31 supports via
  Mesa/PanVK, and enumerates instance extensions (two-call count/poll pattern), reporting
  `VK_KHR_surface` / `VK_KHR_present`.
- Vendored headers: official Khronos Vulkan-Headers 1.3.296.0 headers
  (`vulkan.h`, `vulkan_core.h`, `vk_platform.h` plus the `vk_video/*` headers they
  include) are vendored in `third_party/vulkan/include/vulkan/` (Apache-2.0). They are
  used only by the fork-only Vulkan backend code; the port still does not link against
  `libvulkan` (entry points are dlsym'd).
- Step 1+2+3a backend (`engine/gfx/portmaster/vulkan_backend.c`): creates a Vulkan
  instance with apiVersion clamped to 1.3 and the instance extensions required by SDL
  (`SDL_Vulkan_GetInstanceExtensions`), an SDL window with `SDL_WINDOW_VULKAN`, a surface
  (`SDL_Vulkan_CreateSurface`), enumerates the physical devices (two-call count/alloc/fill
  pattern), queries `vkGetPhysicalDeviceQueueFamilyProperties` for the first queue family
  with `VK_QUEUE_GRAPHICS_BIT`, creates the logical device with `VK_KHR_swapchain` enabled
  and one queue from that family, then queries surface capabilities/formats/present modes,
  creates a swapchain (preferring `VK_FORMAT_*_SRGB` and `VK_PRESENT_MODE_MAILBOX_KHR`,
  falling back to FIFO) and the image views, a render pass (clear+store, present-src
  final layout), one framebuffer per swapchain image, a command pool + one command buffer
  per image (recorded to clear to a color), image-available/render-finished semaphores and
  an in-flight fence, and `osk_vulkan_backend_render_frame()` (acquire, submit, present).
  `osk_vulkan_backend_shutdown` destroys views, swapchain, device and instance. Next step:
  the SceGxm->Vulkan renderer (pipelines, descriptors, draw calls).
- Selection: `main_portmaster.c` logs the probe result after video init; `OSK_PM_VULKAN=1`
  forces the backend path. If the backend init succeeds it logs the instance (api 1.3)
  and device/queue readiness, the enumerated device count, the swapchain image count
  and render pass/frame readiness. GLES 3.1 remains the default renderer until the
  SceGxm->Vulkan backend lands.
- Covered by `tests/vulkan.cmake` / `tests/vulkan_probe_test.c` and
  `tests/vulkan_backend_test.c` (skip when no loader).
