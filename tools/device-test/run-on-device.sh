#!/bin/bash
# SSH test runner for OpenSK device tests.
# Usage: DEVICE_IP=192.168.1.100 DEVICE_USER=root ./run-on-device.sh <test>
# Tests: smoke, gl-context, shader-bench, perf, full

set -e

DEVICE_IP="${DEVICE_IP:-}"
DEVICE_USER="${DEVICE_USER:-root}"
DEVICE_PASS="${DEVICE_PASS:-}"
REMOTE_DIR="${REMOTE_DIR:-/tmp/opensk-test}"
LOCAL_DIR="$(cd "$(dirname "$0")" && pwd)"

if [ -z "$DEVICE_IP" ]; then
    echo "Error: DEVICE_IP not set. Usage: DEVICE_IP=192.168.1.100 $0 <test>"
    exit 1
fi

SSH_OPTS="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null"
if [ -n "$DEVICE_PASS" ]; then
    SSH_CMD="sshpass -p '$DEVICE_PASS' ssh $SSH_OPTS $DEVICE_USER@$DEVICE_IP"
    SCP_CMD="sshpass -p '$DEVICE_PASS' scp $SSH_OPTS"
else
    SSH_CMD="ssh $SSH_OPTS $DEVICE_USER@$DEVICE_IP"
    SCP_CMD="scp $SSH_OPTS"
fi

run_ssh() { eval "$SSH_CMD" "$@"; }
run_scp() { eval "$SCP_CMD" "$@"; }

# Build test binaries if needed
build_tests() {
    echo "Building test binaries..."
    cd "$LOCAL_DIR"
    make -f Makefile 2>&1 | tail -5
    if [ ! -f sdl-gles-test ] || [ ! -f shader-bench ]; then
        echo "Build failed!"
        exit 1
    fi
    echo "Build OK"
}

# Deploy binaries to device
deploy() {
    echo "Deploying to $DEVICE_IP..."
    run_ssh "mkdir -p $REMOTE_DIR" 2>/dev/null
    run_scp "$LOCAL_DIR/sdl-gles-test" "$DEVICE_USER@$DEVICE_IP:$REMOTE_DIR/" 2>/dev/null
    run_scp "$LOCAL_DIR/shader-bench" "$DEVICE_USER@$DEVICE_IP:$REMOTE_DIR/" 2>/dev/null
    echo "Deployed"
}

# Run a test on the device
run_test() {
    local test_name="$1"
    echo "=== Running $test_name on $DEVICE_IP ==="
    case "$test_name" in
        smoke)
            run_ssh "cd $REMOTE_DIR && ./sdl-gles-test 60" 2>&1
            ;;
        gl-context)
            run_ssh "cd $REMOTE_DIR && ./sdl-gles-test 1" 2>&1
            ;;
        shader-bench)
            run_ssh "cd $REMOTE_DIR && ./shader-bench 5" 2>&1
            ;;
        perf)
            run_ssh "cd $REMOTE_DIR && ./sdl-gles-test 300" 2>&1
            ;;
        full)
            echo "--- GL Context Test ---"
            run_ssh "cd $REMOTE_DIR && ./sdl-gles-test 1" 2>&1
            echo ""
            echo "--- Shader Benchmark ---"
            run_ssh "cd $REMOTE_DIR && ./shader-bench 5" 2>&1
            echo ""
            echo "--- Performance Test (300 frames) ---"
            run_ssh "cd $REMOTE_DIR && ./sdl-gles-test 300" 2>&1
            ;;
        *)
            echo "Unknown test: $test_name"
            echo "Available: smoke, gl-context, shader-bench, perf, full"
            exit 1
            ;;
    esac
}

# Main
TEST="${1:-full}"

if [ "$TEST" != "smoke" ] || [ ! -f "$LOCAL_DIR/sdl-gles-test" ]; then
    build_tests
fi

deploy
run_test "$TEST"

echo ""
echo "=== Test complete ==="
