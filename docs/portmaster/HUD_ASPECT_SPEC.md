# PortMaster HUD aspect spec (4:3 / 16:9)

Status: pending implementation (saved as a spec only; do not implement yet).

## Requirement

The in-game HUD must be able to switch between a 4:3 layout and a 16:9 layout based on the
selected render resolution / effective aspect ratio.

The HUD must not be stretched with the framebuffer. Each mode keeps the original HUD element
proportions (square virtual pixels) and only changes its layout anchors/positions to fit the
active aspect ratio.

## Expected behavior

- **16:9** (`aspect ≈ 16/9`, for example `854x480`, `960x540`, `960x544`, `1280x720`):
  use the 16:9 HUD layout.
  - The baked Skyrim HUD is authored on a 960x544 virtual canvas.
  - Keep the original top, center and bottom placement inside a 16:9 canvas.
  - The 4 px difference between 540 and 544 must not leave HUD elements clipped off-screen.
- **4:3** (`aspect ≈ 4/3`, for example `640x480`, `800x600`, `1024x768`, `960x720`):
  use the 4:3 HUD layout.
  - Virtual canvas is 960x720 (same 960 width, taller height) so pixels stay square.
  - Top elements (compass, enemy bar, location banner) stay anchored to the top.
  - Center elements (crosshair, prompts, quest notifications) stay centered vertically.
  - Bottom elements (health/magicka/stamina meters, charge meters, subtitles, messages that sit
    at the bottom, "Back" hint) stay anchored to the bottom.
  - Preserve element sizes; do not vertically stretch sprites or fonts.
  - No HUD element may move outside the visible canvas.
- Other aspect ratios should continue to follow the same anchor rules between the 4:3 and 16:9
  layouts where applicable.
- Both HUD paths must behave consistently:
  - the baked HUD from `hud.osk` (`hud_art_build` / `osk_hud_subtitle` / messages / quest
    updates / sneak / arrow / location / help / "You Died");
  - the fallback rect/text HUD in `hud.c` when `hud.osk` is not present.

## Layout source of truth

- Aspect must be derived from the effective render resolution / configured internal aspect
  (`osk_pm_config_internal_aspect` and `osk_ui_screen_w/screen_h`), not from a single hardcoded
  height threshold.
- The HUD mode/layout should update when the configured resolution or aspect changes, so choosing
  a 4:3 resolution gives the 4:3 layout and choosing a 16:9 resolution gives the 16:9 layout.
- Startup configuration (`conf/opensk.cfg` `resolution=` and `aspect=`) is the minimum supported
  path; runtime resolution/aspect changes should recompute the HUD layout on the next built frame.

## Acceptance checks

- `640x480` (or `800x600`) renders the 4:3 HUD: compass at the top, crosshair at the vertical
  center, meters/subtitles at the bottom, everything inside the 960x720 virtual canvas.
- `854x480`, `960x544` and `1280x720` render the 16:9 HUD: elements stay inside the visible
  16:9 canvas and match the original 960x544 layout (with no bottom clipping at 960x540).
- Compare the same HUD state (compass + crosshair + all three meters + subtitle) at 4:3 and 16:9:
  sizes identical, anchors preserved, no stretching.
- Fallback rect HUD without `hud.osk` behaves as above.
- Switching between 4:3 and 16:9 resolutions does not require re-authoring `hud.osk` and does not
  require the user to manually pick a HUD layout separate from the resolution.
