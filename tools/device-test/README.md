# Device Test Tools for OpenSK Port

Synthetic test tools for running OpenSK on a remote device (nuubOS, PortMaster)
via SSH. These tools help validate the port on actual hardware (Mali-G31,
Panfrost, Wayland/KMS).

## Prerequisites

- SSH access to the target device (nuubOS uses dropbear on port 22).
- The port must be installed on the device (via PortMaster or manual copy).
- Converted Skyrim data in `gamedata/` (or use `OSK_PM_SKIP_PRECOMPILE=1` for
  smoke tests without data).

## Files

- `run-on-device.sh` — SSH test runner. Deploys a test binary, runs it, collects
  logs and timing.
- `smoke-test.sh` — Runs on the device. Launches the port with test env vars and
  checks for crashes/errors.
- `gl-context-test.sh` — Tests GLES 3.1 context creation on the device.
- `perf-test.sh` — Runs the port and collects performance metrics.

## Usage

### From the host (deploy + run)

```bash
# Set device connection
export DEVICE_IP=192.168.1.100
export DEVICE_USER=root
export DEVICE_PASS=  # empty if SSH key auth

# Run smoke test
./tools/device-test/run-on-device.sh smoke

# Run full test suite
./tools/device-test/run-on-device.sh full

# Run specific test
./tools/device-test/run-on-device.sh gl-context
./tools/device-test/run-on-device.sh perf
./tools/device-test/run-on-device.sh shader-bench
```

### On the device (manual)

```bash
# SSH into device
ssh root@<device-ip>

# Run smoke test
cd /roms/ports/opensk
./tools/device-test/smoke-test.sh

# Check logs
cat /roms/ports/opensk/log.txt
```

## Test Descriptions

### Smoke Test
- Launches the port with `OSK_PM_SKIP_PRECOMPILE=1` and `OSK_WINDOWED=1`.
- Checks if the binary starts without crashing.
- Verifies the log file contains no fatal errors.
- Reports pass/fail.

### GL Context Test
- Verifies that GLES 3.1 context creation works on the device.
- Checks the renderer string and version.
- Reports whether Panfrost/Mali is detected.

### Performance Test
- Runs the port for 30 seconds with `OSK_PM_SKIP_PRECOMPILE=1`.
- Collects FPS (from log if available), memory usage (RSS), and CPU usage.
- Reports metrics.

### Shader Benchmark
- Runs the port with shader precompile enabled.
- Measures startup time (time to first frame).
- Reports shader compile time.

## Environment Variables for Testing

| Variable | Value | Purpose |
|---|---|---|
| `OSK_PM_SKIP_PRECOMPILE=1` | Skip shader precompile | Faster startup for smoke tests |
| `OSK_WINDOWED=1` | Windowed mode | Avoid fullscreen on device |
| `OSK_WINDOW_W=640 OSK_WINDOW_H=480` | Window size | Match device resolution |
| `OSK_PM_FORCE_ES30=1` | Force ES 3.0 | Test ES 3.0 fallback |
| `OSK_PM_FORCE_CPU_BC=1` | Force CPU BC decode | Test BC decode fallback |
| `OSK_PM_ASPECT=auto` | Auto aspect ratio | Default |
| `OSK_PM_FPS=30` | 30 FPS target | Test lower FPS target |
| `OSK_PM_DRAW_DISTANCE=0.5` | Half draw distance | Test draw distance |
| `OSK_SHADOW_QUALITY=0` | No shadows | Test without shadows |

## Expected Results on nuubOS (Mali-G31, Panfrost)

| Metric | Expected |
|---|---|
| GL context | GLES 3.1 (Panfrost) |
| Renderer string | "Panfrost" or "Mali-G31" |
| ES version | OpenGL ES 3.1 or 3.2 |
| Shader precompile | May take 10-30s (use SKIP_PRECOMPILE for smoke tests) |
| Memory (RSS) | ~300-500MB (without full game data) |
| FPS (640x480, no shadows) | 30-60 FPS |
| Startup time (with precompile) | 10-30s |
| Startup time (skip precompile) | 2-5s |

## Troubleshooting

- **"No converted Skyrim data"**: The port requires converted game data. Use
  `OSK_PM_SKIP_PRECOMPILE=1` for smoke tests without data.
- **"Could not create GL context"**: The device may not support GLES 3.1. Try
  `OSK_PM_FORCE_ES30=1`.
- **Black screen**: May be a Wayland/EGL issue. Check `SDL_VIDEODRIVER` is set
  to `wayland` on nuubOS.
- **Slow startup**: Use `OSK_PM_SKIP_PRECOMPILE=1` to skip shader precompile.
- **High memory usage**: Enable zram in the launcher or reduce resolution.
