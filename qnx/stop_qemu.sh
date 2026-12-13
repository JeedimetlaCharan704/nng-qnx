#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VM_DIR="${NNG_VM_DIR:-$ROOT_DIR/.build-work/qnx_vm}"

if [ -f "${VM_DIR}/output/qemu.pid" ]; then
    PID="$(cat "${VM_DIR}/output/qemu.pid")"
    if kill -0 "${PID}" 2>/dev/null; then
        kill "${PID}"
        echo "Stopped QNX QEMU VM (PID ${PID})."
    fi
    rm -f "${VM_DIR}/output/qemu.pid"
else
    echo "No running QEMU PID file found in ${VM_DIR}/output/qemu.pid."
fi
