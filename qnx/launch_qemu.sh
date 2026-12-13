#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VM_DIR="${NNG_VM_DIR:-$ROOT_DIR/.build-work/qnx_vm}"
SSH_PUB="${QNX_SSH_PUBKEY:-$HOME/.ssh/id_ed25519.pub}"
SSH_PORT="${QNX_SSH_PORT:-2222}"
RAM="${QNX_VM_RAM:-1G}"
CPUS="${QNX_VM_CPUS:-2}"

if [ -z "${QNX_HOST:-}" ] || [ -z "${QNX_TARGET:-}" ]; then
    if [ -f "${HOME}/qnx800/qnxsdp-env.sh" ]; then
        # shellcheck disable=SC1091
        source "${HOME}/qnx800/qnxsdp-env.sh"
    else
        echo "ERROR: QNX_HOST/QNX_TARGET not set. Source qnxsdp-env.sh first." >&2
        exit 1
    fi
fi

if [ ! -f "${SSH_PUB}" ]; then
    mkdir -p "$(dirname "${SSH_PUB}")"
    ssh-keygen -q -t ed25519 -N "" -f "${SSH_PUB%.pub}"
fi

mkdir -p "${VM_DIR}"
if [ ! -f "${VM_DIR}/output/disk-qemu.vmdk" ] || [ ! -f "${VM_DIR}/output/ifs.bin" ]; then
    echo "==> Generating QNX 8.0 x86_64 QEMU image via mkqnximage..."
    (cd "${VM_DIR}" && mkqnximage --type=qemu --arch=x86_64 --ram="${RAM}" --cpu="${CPUS}" --ssh-ident="${SSH_PUB}" --noprompt --build=all)
fi

if [ -f "${VM_DIR}/output/qemu.pid" ] && kill -0 "$(cat "${VM_DIR}/output/qemu.pid")" 2>/dev/null; then
    echo "QNX QEMU VM is already running (PID $(cat "${VM_DIR}/output/qemu.pid"))."
    exit 0
fi

KVM_ARGS=(--cpu max)
if [ -w /dev/kvm ]; then
    KVM_ARGS=(--enable-kvm --cpu host)
fi

echo "==> Starting QNX 8.0 QEMU (${RAM} RAM, ${CPUS} vCPUs, SSH localhost:${SSH_PORT})..."
(
    cd "${VM_DIR}"
    nohup qemu-system-x86_64 \
        -pidfile output/qemu.pid \
        -nographic \
        -serial file:output/serial.log \
        -m "${RAM}" \
        -smp "${CPUS}" \
        "${KVM_ARGS[@]}" \
        -drive file=output/disk-qemu.vmdk,if=ide,id=drv0 \
        -netdev "user,id=net0,hostfwd=tcp::${SSH_PORT}-:22" \
        -device virtio-net-pci,netdev=net0 \
        -object rng-random,filename=/dev/urandom,id=rng0 \
        -device virtio-rng-pci,rng=rng0 \
        -kernel output/ifs.bin \
        >/dev/null 2>&1 </dev/null &
)

echo "==> Waiting for QNX sshd on port ${SSH_PORT}..."
for _ in $(seq 1 30); do
    if ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=2 -p "${SSH_PORT}" root@127.0.0.1 "uname -a" 2>/dev/null; then
        echo "==> QNX 8.0 QEMU is ready."
        exit 0
    fi
    sleep 2
done

echo "ERROR: Timed out waiting for QNX sshd. Check ${VM_DIR}/output/serial.log" >&2
exit 1
