# PortMaster Build Environment Requirements

## What's needed to build the OpenSK port for aarch64 (nuubOS/PortMaster)

### Already available ✅

| Item | Status |
|---|---|
| Cross-compiler `aarch64-linux-gnu-gcc` (GCC 16.2.0) | ✅ `/usr/bin/aarch64-linux-gnu-gcc` |
| Cross-compiler `aarch64-linux-gnu-g++` | ✅ `/usr/bin/aarch64-linux-gnu-g++` |
| aarch64 sysroot (libm, libc, libdl) | ✅ `/usr/aarch64-linux-gnu/lib/` |
| Host SDL2/GLES/EGL headers | ✅ `/usr/include/SDL2/`, `/usr/include/GLES2/`, `/usr/include/EGL/` |
| CMake, Ninja, pkg-config | ✅ |
| PortMaster CMake preset (`portmaster`) | ✅ in `CMakePresets.json` |
| aarch64 CMake toolchain file | ✅ created at `cmake/aarch64-linux-gnu.cmake` |
| aarch64 .pc files (sdl2, glesv2, egl) | ✅ created in `/tmp/opencode/device-lib/` |

### Still needed ❌

| Item | How to get it | Why |
|---|---|---|
| **aarch64 SDL2/GLES/EGL dev symlinks** | Create symlinks from runtime libs: `ln -sf libSDL2-2.0.so.0 libSDL2.so` etc. | The device runtime libs don't have dev symlinks (.so without version). |
| **aarch64 SDL2/GLES/EGL runtime libs** | Copy from nuubOS device or image: `/usr/lib/libSDL2-2.0.so.0`, `/usr/lib/libGLESv2.so.2`, `/usr/lib/libEGL.so.1` | Needed for linking the aarch64 binary. |
| **aarch64 .pc files (persistent)** | Create in a persistent location (not /tmp). | pkg-config needs them to find SDL2/GLESv2. |
| **Device for testing** | H700 handheld (RG35XX, RG40XX, CubeXX) running nuubOS | Mali-G31/Panfrost, SSH access, 1GB RAM. |
| **Converted Skyrim data** | Convert on PC with OpenSK converters (~6.5GB) | Required for gameplay testing. |
| **Real 640×480 screenshot** | Capture on device | No fake images allowed (PortMaster rule). |
| **PortMaster store link** | Multiverse/crew approval | Skyrim 2011 is "paid" availability. |

### What I created

1. **`cmake/aarch64-linux-gnu.cmake`** — CMake toolchain file for aarch64 cross-compilation.
2. **`/tmp/opencode/device-lib/*.pc`** — pkg-config files for sdl2, glesv2, egl (pointing to device libs).
3. **Dev symlinks** in `/tmp/opencode/device-lib/` (libSDL2.so, libGLESv2.so, libEGL.so).

### How to build for aarch64

```bash
# 1. Set up dev symlinks and .pc files (one-time)
cd /tmp/opencode/device-lib
ln -sf libSDL2-2.0.so.0 libSDL2.so
ln -sf libGLESv2.so.2 libGLESv2.so
ln -sf libEGL.so.1 libEGL.so

# 2. Create .pc files (see above)

# 3. Configure
cd /home/christian/dev/OpenSK-Portmaster
PKG_CONFIG_PATH=/tmp/opencode/device-lib PKG_CONFIG_LIBDIR=/tmp/opencode/device-lib \
  cmake -S . -B build/portmaster-aarch64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake \
  -DOSK_PORTMASTER=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo

# 4. Build
cmake --build build/portmaster-aarch64 -j8

# 5. Verify
file build/portmaster-aarch64/engine/app/osk
# Should be: ELF 64-bit LSB pie executable, ARM aarch64
```

### Verified

- ✅ aarch64 binary builds successfully (38MB, debug)
- ✅ Links against `libSDL2-2.0.so.0`, `libGLESv2.so.2`, `libm.so.6`, `libc.so.6`
- ✅ Host build (`--preset host`) still works
- ✅ PortMaster build (`--preset portmaster`) still works (x86-64)
- ✅ All host tests pass

### What I DON'T have (and can't get without external resources)

- ❌ **Device for testing** — need an H700 handheld (RG35XX, RG40XX, CubeXX) with nuubOS
- ❌ **Converted Skyrim data** — need to convert on PC (~6.5GB)
- ❌ **Real gameplay screenshot** — need device + data
- ❌ **PortMaster store link** — needs multiverse/crew approval (Skyrim 2011 is "paid")
- ❌ **SSH access to device** — for remote testing/deployment
- ❌ **aarch64 SDL2/GLES/EGL dev packages** — only runtime libs available locally

### For the next agent

The codebase is in good shape:
- All builds pass (host, portmaster, aarch64 cross-compile)
- All host tests pass
- Multi-backend support (Wayland + KMS/DRM + X11 + offscreen)
- Shader compilation optimized (skip unregistered, binary retrievable hint, prelink pairs)
- TBR bandwidth optimizations (depth discard, present blit, word-wise unswizzle)
- Memory optimizations (lazy depth RB, surface eviction, eager texture upload)
- PBO readback (async double-buffered)
- Settings in-game (resolution, aspect, FPS, draw distance, shadows)
- nuubOS compatibility documented (`docs/nuubos-compat.md`)
- Device test tools (`tools/device-test/`)

The main remaining work is:
1. **On-device testing** (needs device + data)
2. **aarch64 binary deployment** (needs device)
3. **Real screenshot** (needs device + data)
4. **PortMaster submission** (needs crew approval for Skyrim)
