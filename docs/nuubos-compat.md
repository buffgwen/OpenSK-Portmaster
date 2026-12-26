# OpenSK Port — nuubOS Compatibility Notes

Date: 2026-12-26
Author: agent session (OpenSK-Portmaster)

## 1. What nuubOS is

nuubOS ("Beacon") is a Buildroot-based Linux OS for Allwinner H700 handhelds
(RG35XX family, RG40XX-H/V, RG CubeXX, etc.). It runs PortMaster ports via
`portsd` (sandbox, own user/PID namespace, cgroup, OOM group). There is **no X11**:
the compositor is **Wayland (labwc)** on Panfrost (Mesa 26.x, GLES 3.1).

Key facts:
- aarch64 only (64-bit). 32-bit armhf ports need a downloaded runtime squashfs.
- 1 GB RAM, 4× Cortex-A53 @ up to 1.4 GHz.
- Panels: 640×480 (RG35XX/RG40XX), 720×480 (RG34XX), 720×720 (CubeXX).
- Storage: SD1 = system/state/userdata; SD2 = games card (optional).
- PortMaster integration: `BASH_ENV=/usr/lib/nuubos/ports/bash-env.sh` for game sessions.
- GL shim (`libgl_nuubos_shim.so`) is preloaded for ALL ports but only intercepts
  desktop GL entry points. **Native GLES programs stay untouched.**

## 2. What our port is

OpenSK-Vita ported to PortMaster:
- Native **OpenGL ES 3.1** (preferred) with ES 3.0 fallback.
- aarch64 binary (`osk.aarch64`).
- SDL2 for windowing/input/audio.
- Configurable: resolution (default 640×480), aspect ratio, FPS target, draw distance,
  shadow quality, control remapping.
- PortMaster packaging: `OpenSK.sh`, `port.json` v4, `gameinfo.xml`, gptokeyb2, zram
  optional in launcher.
- Requires converted Skyrim (2011) game data (~6.5 GB) in `gamedata/`.

## 3. What nuubOS provides (compatible)

| Requirement | nuubOS status |
|---|---|
| libSDL2 2.30 | ✅ in image |
| libGLESv2 / libEGL (Mesa Panfrost) | ✅ in image |
| libgbm, libdrm | ✅ in image |
| GLES 3.1 support (Panfrost) | ✅ Mesa 26.x |
| S3TC/RGTC texture compression | ✅ Panfrost |
| Wayland compositor (labwc) | ✅ |
| PortMaster integration (portsd) | ✅ |
| gptokeyb2 | ✅ (PortMaster runtime) |
| SDL_GAMECONTROLLERCONFIG | ✅ set by mod_nuubOS.txt |
| SDL_VIDEODRIVER=wayland | ✅ set by mod_nuubOS.txt |
| 1 GB RAM | ✅ (with zram optional) |
| aarch64 architecture | ✅ |

## 4. What nuubOS LACKS or may cause issues

### 4.1 No X11 — SDL2 must use Wayland backend
- Our port uses `SDL_WINDOW_OPENGL` with `SDL_GL_CONTEXT_PROFILE_ES`. On Wayland,
  SDL2 creates an EGL context. This **must be verified** on nuubOS — we have only
  tested with `SDL_VIDEODRIVER=x11`.
- `SDL_GL_SetSwapInterval(0)` (no vsync) may not be supported on Wayland. SDL2 may
  silently ignore it or fall back to vsync, causing frame pacing issues.
- `SDL_ShowCursor(SDL_DISABLE)` should work on Wayland.

### 4.2 No GLX — not an issue
- Our port does not use GLX. SDL2 abstracts the display server. ✅

### 4.3 EGL_PLATFORM is NOT set (readonly without value in bash-env.sh)
- bash-env.sh makes `EGL_PLATFORM` readonly WITHOUT a value. PortMaster launchers
  export `EGL_PLATFORM=surfaceless` later, but this **fails silently** (readonly).
- For native GLES on Wayland, `EGL_PLATFORM` should be unset or `wayland`. Since
  bash-env.sh makes it readonly without a value, and mod_nuubOS.txt does NOT set it,
  `EGL_PLATFORM` will be **unset**. SDL2 should detect Wayland automatically. ✅
- But if any PortMaster launcher or mod file sets `EGL_PLATFORM=surfaceless`, it
  would break our port. Need to verify no one sets it for native GLES ports.

### 4.4 SDL_RENDER_DRIVER is NOT set (readonly without value)
- Our port does not use SDL_Renderer (uses SDL_GL). Not relevant. ✅

### 4.5 gptokeyb2 may interfere with nuubOS input
- Our `OpenSK.sh` always launches gptokeyb2. On nuubOS, portsd provides gamepad
  input via virtual gamepads. gptokeyb2 maps gamepad to keyboard. If both are
  active, there may be double input.
- **Recommendation**: conditionally launch gptokeyb2 only if the port doesn't
  natively support gamepads. Our port DOES support gamepads (SDL2 input), so
  gptokeyb2 may not be needed on nuubOS. But removing it from OpenSK.sh would
  break other CFWs that rely on it.
- Alternatively, nuubOS could set an env var to skip gptokeyb2.

### 4.6 Display scaling (panel_scale)
- nuubOS applies `panel_scale` 1.125 for 720×720 and 720×480 panels.
- Our port uses `SDL_GL_GetDrawableSize()` for present (letterbox). If the drawable
  size is scaled, the letterbox calculations might be off.
- **Recommendation**: test on nuubOS panels and adjust if needed.

### 4.7 Shader precompile performance
- Our port precompiles 899 shader stages at startup (~3.1s on desktop NVIDIA).
  On Mali-G31 via Panfrost, this will take longer (possibly 10-30s).
- The port has `OSK_PM_SKIP_PRECOMPILE=1` to skip precompile (compiles async
  in-game). Also has program binary cache (may not work on Panfrost).
- **Recommendation**: set `OSK_PM_SKIP_PRECOMPILE=1` in the nuubOS launcher or
  document it for users.

### 4.8 Memory on 1GB device
- Our port needs ~700MB shared (textures, render targets, shader objects, PBOs).
- nuubOS has 1GB RAM. Should be OK but tight with the OS + other processes.
- The launcher has optional zram (512MB). nuubOS might also have zram.
- **Recommendation**: test memory usage on device; enable zram if needed.

### 4.9 Storage for converted data
- Our port needs ~6.5GB of converted Skyrim data in `gamedata/`.
- nuubOS stores user data on SD1 (SYSTEM/STATE/USERDATA). The port folder is on
  USERDATA (exFAT). 6.5GB on exFAT is fine but cluster size matters.
- **Recommendation**: document the storage requirement.

### 4.10 RG28XX screen orientation
- RG28XX has a 480×640 panel mounted sideways (rotation 270). Our port assumes
  landscape. nuubOS handles rotation via device tree (`rotation = <270>`).
- SDL2 on Wayland should respect the compositor's output transform.
- **Recommendation**: test on RG28XX.

### 4.11 Wayland testing (partial)
- Our port has been tested with `SDL_VIDEODRIVER=wayland` on this Linux PC (KDE
  kwin_wayland compositor). The ES 3.1 context was created successfully and the
  renderer string was reported correctly ("NVIDIA GeForce GTX 1660 SUPER",
  "OpenGL ES 3.2"). The Wayland + EGL code path works.
- However, it has NOT been tested with Mesa Panfrost (nuubOS uses Panfrost, not
  NVIDIA). The Mesa EGL library could not be loaded under kwin_wayland (which uses
  NVIDIA EGL for its own compositor). On nuubOS, the compositor (labwc) uses
  Panfrost (Mesa), so the Mesa EGL library should work there.
- **Recommendation**: test on nuubOS or a Wayland compositor with Mesa (e.g.,
  Weston + Mesa on a Linux PC) before deploying to nuubOS.

### 4.12 Multi-backend support (Wayland + KMS/DRM + X11 + offscreen)
- The port now supports multiple SDL2 video backends without code changes:
  - **Wayland**: `SDL_VIDEODRIVER=wayland` (nuubOS, labwc)
  - **KMS/DRM**: `SDL_VIDEODRIVER=kmsdrm` (headless OSes without desktop)
  - **X11**: `SDL_VIDEODRIVER=x11` (desktop Linux)
  - **Offscreen**: `SDL_VIDEODRIVER=offscreen` (headless testing/CI)
- `SDL_GL_SetSwapInterval(0)` falls back to 1 (vsync) if immediate swap is not
  supported by the backend.
- The port does not set `SDL_VIDEODRIVER` itself; it relies on the OS environment.
- nuubOS sets `SDL_VIDEODRIVER="wayland"` via mod_nuubOS.txt.
- Most handheld OSes (without desktop) set `SDL_VIDEODRIVER=kmsdrm` or leave it
  unset (SDL2 auto-detects).

### 4.13 No native GLES on Wayland testing with Mesa Panfrost
- Our port uses `SDL_WINDOW_OPENGL` with `SDL_GL_CONTEXT_PROFILE_ES`. On Wayland,
  SDL2 uses EGL. Verified with NVIDIA driver on kwin_wayland. Need to verify
  with Mesa Panfrost on nuubOS.
- **Recommendation**: test on nuubOS or a Wayland compositor with Mesa (e.g.,
  Weston + Mesa on a Linux PC).

### 4.13 GL shim preloaded
- The GL shim (`libgl_nuubos_shim.so`) is preloaded for ALL ports. It only
  intercepts desktop GL entry points. "native GLES programs stay untouched."
- Our port uses GLES 3.1, so the shim should not affect it. But the shim might
  intercept `dlopen`/`dlsym` (we no longer use these after removing Vulkan).
- **Recommendation**: verify the shim doesn't interfere with our port.

### 4.14 `SDL_GL_SetSwapInterval(0)` on Wayland
- On Wayland, SDL2 might not support immediate swap (no vsync disable). This could
  cause frame pacing issues but is not a blocker.
- **Recommendation**: test and adjust if needed.

### 4.15 `SDL_ShowCursor(SDL_DISABLE)` on Wayland
- Should work on Wayland. Minor.

### 4.16 `SDL_GL_GetDrawableSize` with scaling
- nuubOS applies panel_scale for some panels. This might return scaled dimensions.
- Our port uses a fixed virtual canvas (960× based on aspect ratio). The drawable
  size only affects present (letterbox). If scaled, letterbox might be off.
- **Recommendation**: test and adjust.

## 5. Multi-backend support (Wayland + KMS/DRM + X11 + offscreen)

The port now supports multiple SDL2 video backends without code changes:

| Backend | Env var | Use case |
|---|---|---|
| Wayland | `SDL_VIDEODRIVER=wayland` | nuubOS (labwc), Wayland compositors |
| KMS/DRM | `SDL_VIDEODRIVER=kmsdrm` | Headless OSes without desktop (most handheld OSes) |
| X11 | `SDL_VIDEODRIVER=x11` | Desktop Linux |
| Offscreen | `SDL_VIDEODRIVER=offscreen` | Headless testing/CI |

- `SDL_GL_SetSwapInterval(0)` falls back to 1 (vsync) if immediate swap is not
  supported by the backend.
- The port does not set `SDL_VIDEODRIVER` itself; it relies on the OS environment.
- nuubOS sets `SDL_VIDEODRIVER="wayland"` via mod_nuubOS.txt.
- Most handheld OSes (without desktop) set `SDL_VIDEODRIVER=kmsdrm` or leave it
  unset (SDL2 auto-detects).

## 6. Recommended changes to our port for nuubOS

1. **Set `OSK_PM_SKIP_PRECOMPILE=1`**: In the nuubOS launcher or document it for
   users, to avoid long startup times on Mali-G31.

2. **Consider removing gptokeyb2**: Our port natively supports gamepads (SDL2
   input). gptokeyb2 might cause double input on nuubOS. But removing it would
   break other CFWs. Consider making it conditional.

3. **Document storage requirement**: ~6.5GB of converted data on SD card.

4. **Document memory requirement**: ~700MB shared; enable zram on low-RAM devices.

5. **Document resolution support**: 640×480 (default), 800×600, 960×544, etc.
   nuubOS panels: 640×480, 720×480, 720×720.

6. **Document aspect ratio support**: 4:3 (default), 16:9, stretch.

7. **Document FPS target**: Configurable via settings. Default 60 FPS.

8. **Document draw distance**: Configurable via settings.

9. **Document shadow quality**: Configurable via settings.

10. **Document control remapping**: Configurable via settings.

11. **Document settings UI**: Fallback path available.

12. **Document HUD aspect switching**: 4:3/16:9 based on resolution.

13. **Document PortMaster packaging**: port.json v4, gameinfo.xml, etc.

## 7. nuubOS-specific things to verify

- [ ] SDL2 on Wayland creates ES 3.1 context successfully on nuubOS (Panfrost).
- [ ] `SDL_GL_SetSwapInterval(0)` works or falls back gracefully on Wayland.
- [ ] `SDL_ShowCursor(SDL_DISABLE)` works on Wayland.
- [ ] `SDL_GL_GetDrawableSize` returns correct dimensions (no scaling issues).
- [ ] `SDL_GL_SwapWindow` works (presents correctly).
- [ ] gptokeyb2 doesn't interfere with SDL2 gamepad input.
- [ ] GL shim doesn't interfere with native GLES.
- [ ] Shader precompile completes in reasonable time (< 30s) on Mali-G31.
- [ ] Memory usage is within 1GB budget.
- [ ] 6.5GB of data fits on SD card.
- [ ] Fullscreen works on labwc.
- [ ] Input (gamepad) works via nuubOS virtual gamepads.
- [ ] Audio (SDL2) works via PipeWire.
- [ ] Storage (SD card) works for data streaming.
- [ ] Threading (job workers on cores 1/2) works on 4-core H700.
- [ ] zram (optional in launcher) works on nuubOS.
- [ ] Control remapping works.
- [ ] Settings UI works (fallback path).
- [ ] HUD switches between 4:3 and 16:9 based on resolution.
- [ ] Port launches and runs on nuubOS.
- [ ] KMS/DRM backend works (for headless OSes without desktop).

## 8. Files to modify for nuubOS compatibility

1. `engine/platform/host/platform_host.c`: Multi-backend support added
   (`SDL_GL_SetSwapInterval(0)` falls back to 1 if not supported).
2. `packaging/portmaster/OpenSK.sh`: Add `OSK_PM_SKIP_PRECOMPILE=1` for nuubOS
   (or document it). Consider making gptokeyb2 conditional.
3. `docs/nuubos-compat.md`: This document.

## 9. Contact / references

- nuubOS repo: /home/christian/dev/nuubOS
- nuubOS docs: docs/dev/gl-shim.md, docs/dev/platform.md, docs/dev/external-apps.md
- OpenSK port: /home/christian/dev/OpenSK-Portmaster
- PortMaster reference: portmaster-ai-complete-reference.md

## 8. Contact / references

- nuubOS repo: /home/christian/dev/nuubOS
- nuubOS docs: docs/dev/gl-shim.md, docs/dev/platform.md, docs/dev/external-apps.md
- OpenSK port: /home/christian/dev/OpenSK-Portmaster
- PortMaster reference: portmaster-ai-complete-reference.md
