#!/bin/bash
# Demo script to test the scheduler delay tracker
# Run this to generate load and see the eBPF metrics

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build"

echo "=== eBPF Scheduler Delay Demo ==="
echo ""

# Check if built
if [ ! -f "$BUILD_DIR/sched_delay" ]; then
    echo "Error: sched_delay not built. Run 'make' first."
    exit 1
fi

# Check for root
if [ "$EUID" -ne 0 ]; then
    echo "This demo requires root. Re-running with sudo..."
    exec sudo "$0" "$@"
fi

# Function to cleanup background processes
cleanup() {
    echo ""
    echo "Cleaning up..."
    kill $STRESS_PID 2>/dev/null || true
    kill $EBPF_PID 2>/dev/null || true
    exit 0
}

trap cleanup SIGINT SIGTERM

echo "[1] Starting eBPF scheduler delay tracker in background..."
"$BUILD_DIR/sched_delay" -i 3 &
EBPF_PID=$!
sleep 2

echo "[2] Generating CPU load with stress-ng (if available)..."
if command -v stress-ng &> /dev/null; then
    stress-ng --cpu 4 --timeout 30s &
    STRESS_PID=$!
    echo "    Running stress-ng for 30 seconds..."
else
    echo "    stress-ng not found, using fallback load generator..."
    # Fallback: simple CPU load
    for i in {1..4}; do
        (while true; do :; done) &
        STRESS_PID=$!
    done
    echo "    Running load for 30 seconds..."
    sleep 30
    pkill -P $$
fi

echo "[3] Waiting for load test to complete..."
wait $STRESS_PID 2>/dev/null || true

echo "[4] Collecting final metrics for 5 more seconds..."
sleep 5

cleanup
