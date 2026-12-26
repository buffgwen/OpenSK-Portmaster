#!/bin/bash
# Smoke test for OpenSK port on device.
# Run on the device: cd /roms/ports/opensk && ./tools/device-test/smoke-test.sh
# Or via SSH: ssh root@<ip> 'cd /roms/ports/opensk && ./tools/device-test/smoke-test.sh'

set -e

PORT_DIR="${PORT_DIR:-/roms/ports/opensk}"
BINARY="${PORT_DIR}/osk.aarch64"

echo "=== OpenSK Smoke Test ==="
echo "Port dir: $PORT_DIR"
echo "Binary: $BINARY"

# Check binary exists
if [ ! -f "$BINARY" ]; then
    echo "FAIL: Binary not found: $BINARY"
    exit 1
fi
echo "PASS: Binary exists"

# Check binary is executable
if [ ! -x "$BINARY" ]; then
    chmod +x "$BINARY"
    echo "Fixed: executable bit set"
fi

# Check gamedata
if [ ! -f "$PORT_DIR/gamedata/opensk_manifest.txt" ]; then
    echo "WARN: No game data found (opensk_manifest.txt missing)"
    echo "      Smoke test will use OSK_PM_SKIP_PRECOMPILE=1"
fi

# Check libraries
for lib in libSDL2-2.0.so.0 libGLESv2.so.2 libEGL.so.1; do
    if ldconfig -p 2>/dev/null | grep -q "$lib"; then
        echo "PASS: $lib available"
    else
        echo "WARN: $lib not found in ldconfig"
    fi
done

# Check SDL video driver
if [ -z "$SDL_VIDEODRIVER" ]; then
    echo "WARN: SDL_VIDEODRIVER not set (mod_nuubOS.txt should set it to 'wayland')"
else
    echo "INFO: SDL_VIDEODRIVER=$SDL_VIDEODRIVER"
fi

# Check display
if [ -n "$DISPLAY_WIDTH" ]; then
    echo "INFO: DISPLAY_WIDTH=$DISPLAY_WIDTH"
fi
if [ -n "$DISPLAY_HEIGHT" ]; then
    echo "INFO: DISPLAY_HEIGHT=$DISPLAY_HEIGHT"
fi

# Run the port with smoke test env vars
echo ""
echo "=== Launching port (smoke test) ==="
cd "$PORT_DIR"
export OSK_PM_SKIP_PRECOMPILE=1
export OSK_WINDOWED=1
export OSK_WINDOW_W=640
export OSK_WINDOW_H=480
export OSK_PM_FPS=30

# Clear old log
> "$PORT_DIR/log.txt"

# Run with timeout (30s max)
timeout 30 ./"$(basename "$BINARY")" 2>&1 | tee "$PORT_DIR/smoke-test-output.txt" || true

# Check results
echo ""
echo "=== Results ==="
if [ -f "$PORT_DIR/log.txt" ]; then
    echo "--- log.txt (last 20 lines) ---"
    tail -20 "$PORT_DIR/log.txt"
    echo ""

    # Check for errors
    if grep -qi "error\|fail\|crash\|segfault" "$PORT_DIR/log.txt"; then
        echo "FAIL: Errors found in log"
        grep -i "error\|fail\|crash\|segfault" "$PORT_DIR/log.txt" | head -5
        exit 1
    else
        echo "PASS: No fatal errors in log"
    fi

    # Check for GL context
    if grep -qi "renderer\|OpenGL ES" "$PORT_DIR/log.txt"; then
        echo "PASS: GL context created"
        grep -i "renderer\|OpenGL ES" "$PORT_DIR/log.txt" | head -3
    else
        echo "WARN: No GL context info in log"
    fi
else
    echo "WARN: No log.txt found"
fi

echo ""
echo "=== Smoke test complete ==="
