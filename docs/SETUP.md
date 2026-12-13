# Setup Log: QNX SDP 8.0 + QEMU on Windows 11 (WSL2 Ubuntu) Without Hardware

Every command and fix below was observed directly while setting up QNX SDP 8.0 on an HP laptop (Windows 11 Home, Intel Core 5 120U, 15.65 GB host RAM with 7.6 GB WSL2 limit, no Raspberry Pi or physical QNX hardware).

## 1. Host Prerequisites (WSL2 Ubuntu)

Installing native Windows CMake/QEMU installers hit UAC/elevation stalls, so the build and virtualization stack was installed cleanly inside **WSL2 Ubuntu**:

```bash
apt-get update
apt-get install -y cmake ninja-build build-essential qemu-system-x86 qemu-system-arm qemu-utils openssh-client curl git libsecret-1-0 gnome-keyring
```

Verified versions and KVM availability:
- `cmake 4.2.3`, `ninja 1.13.2`, `GNU Make 4.4.1`
- `QEMU 10.2.1` (`qemu-system-x86_64`)
- `/dev/kvm` present (`crw-rw---- 1 root kvm`) — enables hardware-accelerated QNX `x86_64` execution with low CPU heat.

## 2. QNX Everywhere & QNX Software Center 2.0.4

1. Registered/signed in to a myQNX account and accepted the non-commercial **QNX Development License Agreement** at `https://www.qnx.com/products/everywhere/`.
2. Deployed the issued SDP 8.0 Non-Commercial Single-User license (`911285-10516468`) to our account email in **myQNX License Manager** (`https://www.qnx.com/account/dashboard/`).
3. Downloaded **QNX Software Center 2.0.4 (Linux Hosts)**: `qnx-setup-2.0.4-202501021438-linux.run` (99.85 MB, MD5 `bca161a97ab3e14189cf8e7c8227fb7d`).
4. Extracted and installed QSC into `/root/qnx/qnxsoftwarecenter`:

```bash
chmod +x qnx-setup-2.0.4-202501021438-linux.run
./qnx-setup-2.0.4-202501021438-linux.run --noexec --target /tmp/qsc_extract
cd /tmp/qsc_extract && bash start.sh -y -d -f -t /root/qnx
```

### Real Issue Hit #1: QSC GUI credential persistence in WSL2
- **Symptom:** After logging in on the first QSC GUI launch, `qnxsoftwarecenter-4.log` stopped at `PersistedCredentialsProvider - saving credentials to disk`, and `org.eclipse.equinox.security.ui` remained empty.
- **Cause:** Minimal WSL2 Ubuntu lacked `libsecret-1-0` and `gnome-keyring` + an active D-Bus session.
- **Fix:** Installed `libsecret-1-0` and `gnome-keyring` and launched QSC under `dbus-run-session`:

```bash
DISPLAY=:0 WAYLAND_DISPLAY=wayland-0 XDG_RUNTIME_DIR=/mnt/wslg/runtime-dir \
  exec dbus-run-session -- /root/qnx/qnxsoftwarecenter/qnxsoftwarecenter
```

5. Installed **QNX Software Development Platform 8.0** into `/root/qnx800` (3.6 GB on disk).
6. Verified the cross-compiler toolchain:

```bash
source /root/qnx800/qnxsdp-env.sh
qcc -V
```

Observed targets: `12.2.0,gcc_ntox86_64` (default), `gcc_ntox86_64_gpp`, `gcc_ntoaarch64le`, `gcc_ntoaarch64le_gpp`.

## 3. Building & Booting QNX 8.0 in QEMU

Generated the QNX 8.0 `x86_64` disk image with an SSH identity key (`1G` RAM, `2` CPUs):

```bash
ssh-keygen -q -t ed25519 -N "" -f ~/.ssh/id_ed25519
mkdir -p ~/workspace/qnx_vm && cd ~/workspace/qnx_vm
mkqnximage --type=qemu --arch=x86_64 --ram=1G --cpu=2 --ssh-ident=~/.ssh/id_ed25519.pub --noprompt --build=all
```

### Real Issue Hit #2: `mkqnximage --run=-h` fails in WSL2 (`Cannot find brctl. Cannot find arp command.`)
- **Symptom:** `mkqnximage --run=-h` attempts NAT/bridge networking (`virbr0`/`br0`), which fails inside WSL2 without `bridge-utils` and `net-tools`.
- **Fix:** Launch `qemu-system-x86_64` directly with the `mkqnximage`-built `output/ifs.bin` and `output/disk-qemu.vmdk`, using **QEMU user-mode (SLIRP) networking** with SSH port forwarding (`hostfwd=tcp::2222-:22`) and `--enable-kvm --cpu host`. See [`qnx/launch_qemu.sh`](../qnx/launch_qemu.sh).

## 4. Phase 1 Verification (`hello_qnx`)

Compiled a test binary checking `uname()` and `clock_getres(CLOCK_MONOTONIC, ...)`:

```bash
qcc -Vgcc_ntox86_64 -O2 -Wall -Wextra -o hello_qnx hello.c
scp -P 2222 hello_qnx root@127.0.0.1:/tmp/hello_qnx
ssh -p 2222 root@127.0.0.1 "uname -a && /tmp/hello_qnx"
```

Observed output inside QNX 8.0 QEMU (`evidence/00-hello-world/qemu-run.txt`):
```text
QNX noname 8.0.0 2026/10/30-09:10:05EDT x86pc x86_64
System: QNX 8.0.0 2026/10/30-09:10:05EDT (x86pc)
CLOCK_MONOTONIC resolution: 0.001000000 s
Hello from QNX 8.0 in QEMU!
```
