# Codelab: Porting an Open-Source C Messaging Library (`nng`) to QNX 8.0 Without Hardware

**Goal:** Learn how to set up **QNX SDP 8.0** on a standard Windows laptop using WSL2 + KVM-accelerated QEMU (no Raspberry Pi or physical board needed), port **NNG (`nanomsg-next-gen`)** to QNX 8.0, diagnose real microkernel & `io-sock` bugs, and measure nanosecond-scale real-time messaging jitter with `ClockCycles()`.

**Time required:** ~30–45 minutes  
**Target OS:** QNX Neutrino RTOS SDP 8.0 (`x86_64`)  
**Upstream project:** [`nanomsg/nng`](https://github.com/nanomsg/nng) (commit `a19fd17`, MIT License)

---

## Step 1: Prepare WSL2 Ubuntu & Virtualization Tools

Inside Windows 11 **WSL2 Ubuntu**, install the build and QEMU tools:

```bash
sudo apt-get update
sudo apt-get install -y cmake ninja-build build-essential \
  qemu-system-x86 qemu-utils openssh-client git \
  libsecret-1-0 gnome-keyring
```

Verify KVM acceleration is available (this keeps CPU load and laptop heat low):

```bash
ls -l /dev/kvm
qemu-system-x86_64 --version
```

> **Troubleshooting:** Installing `libsecret-1-0` and `gnome-keyring` prevents QNX Software Center from silently failing to persist credentials inside headless/WSLg environments.

---

## Step 2: Get Your Free QNX Everywhere License & SDP 8.0

1. Sign in or create a free myQNX account at [QNX Everywhere](https://www.qnx.com/products/everywhere/) and accept the Non-Commercial QNX Development License Agreement.
2. Open **myQNX License Manager** (`https://www.qnx.com/account/dashboard/`), click **Click to deploy to user/s** on your SDP 8.0 license, and deploy it to your myQNX email address.
3. Download **QNX Software Center 2.0.4 (Linux Hosts)** (`qnx-setup-2.0.4-202501021438-linux.run`) from the QNX Download Center, install it, and launch it with D-Bus enabled:

```bash
chmod +x qnx-setup-2.0.4-202501021438-linux.run
./qnx-setup-2.0.4-202501021438-linux.run
# If launching in WSLg:
DISPLAY=:0 dbus-run-session -- ~/qnx/qnxsoftwarecenter/qnxsoftwarecenter
```

4. In QNX Software Center, sign in and install **QNX Software Development Platform 8.0** to `~/qnx800`.
5. Activate the toolchain in your terminal and verify `qcc`:

```bash
source ~/qnx800/qnxsdp-env.sh
qcc -V
```

**Expected output:** `gcc_ntox86_64` and `gcc_ntoaarch64le` targets listed (`12.2.0`).

---

## Step 3: Boot QNX 8.0 in QEMU (Without `brctl` / Bridge Issues)

Generate a lightweight `1 GB` RAM, `2`-vCPU QNX 8.0 `x86_64` VM with SSH access:

```bash
git clone https://github.com/JeedimetlaCharan704/nng-qnx.git
cd nng-qnx
./qnx/launch_qemu.sh
```

> **Why we use `./qnx/launch_qemu.sh` instead of `mkqnximage --run`:**  
> On WSL2, `mkqnximage --run` fails with `Cannot find brctl. Cannot find arp command.` because it expects a Linux NAT bridge (`virbr0`/`br0`). Our script uses `mkqnximage --build=all` to generate the official QNX `ifs.bin` + `disk-qemu.vmdk`, then boots QEMU with **user-mode SLIRP networking** forwarding SSH `localhost:2222 -> guest:22` and `--enable-kvm`.

Verify QNX 8.0 is live:

```bash
ssh -p 2222 root@127.0.0.1 "uname -a && pidin info"
```

---

## Step 4: Cross-Compile `nng` & Understand the 5 QNX 8.0 Fixes

Run the one-command build script:

```bash
./qnx/build.sh
```

Behind the scenes, `build.sh` clones upstream `nanomsg/nng` (`a19fd17`), applies our 5 minimal patches in `patches/`, and cross-compiles with `qnx/qnx800-x86_64.cmake`:

1. **CMake QNX probes (`0001`):** QNX puts `recvmsg`/`sendmsg`/`socketpair` in `-lsocket`, `pthread_setname_np`/`sem_wait`/`pthread_atfork` in `libc` (not `libpthread`), and `AF_INET6` in `<sys/socket.h>`. Fixing these unlocks IPv6 (`tcp6`), scatter-gather UDP, thread names, and all 20 `sockfd` tests.
2. **Stale `AF_UNIX` cleanup (`0002`):** QNX `io-sock` returns `ENOENT` (rather than `ECONNREFUSED`) when connecting to a stale socket file whose listener exited. Checking `lstat` + `S_ISSOCK` on `ENOENT` prevents `EADDRINUSE` on restart.
3. **UDP address validation (`0003`):** QNX `sendto()` returns `ENOENT` instead of `EAFNOSUPPORT` when given an `AF_UNIX` address on an `AF_INET` UDP socket. Rejecting non-INET families upfront returns `NNG_EADDRINVAL`.
4. **Microkernel `/dev/urandom` batching (`0004`):** Without `arc4random()`/`getrandom()`, every 4-byte `nni_random()` call sent a synchronous `MsgSend` IPC request to QNX's `random` resource manager—causing 5.2M-call huge-message tests to time out. Batching reads into a fork-safe 4 KiB pool reduces IPC calls by 1024x.
5. **`socketpair` peer credentials (`0005`):** QNX `io-sock` `socketpair()` FDs return `ENOTCONN` (`257`) on `LOCAL_PEERCRED`, which previously mapped to `NNG_ECLOSED`. Mapping `ENOTCONN`/`ENOPROTOOPT` to `NNG_ENOTSUP` makes `sockfd_test` pass 20/20.

---

## Step 5: Run All 63 Test Executables Inside QNX 8.0

```bash
./qnx/run_tests.sh
```

All **63 test executables** (`aio_test`, `inproc_test`, `ipc_test`, `tcp_test` including `tcp6`, `udp_test`, `sockfd_test`, `ws_test`, `multistress_test`, `cplusplus_pair`, etc.) execute directly on QNX 8.0 inside QEMU and pass (`TEST_SUMMARY: pass=63 fail=0`).

---

## Step 6: Measure Real-Time Jitter & Avoid Priority Inversion

`./qnx/run_tests.sh` also executes `nng_qnx_rt_bench`, which uses QNX `<sys/neutrino.h>` `ClockCycles()` (`~2.496 GHz`) to measure `p50`/`p95`/`p99`/`p99.9`/`max` latency under 100% CPU contention (`2` `SCHED_RR` priority-10 hog threads):

- **Default priority (10 RR):** `p50 = 17,006 µs`, `p99 = 37,068 µs` (`50 msg/s`)
- **`SCHED_FIFO` prio 25 on app only:** `p50 = 4,146 µs`, `p99 = 8,995 µs` (`204 msg/s` — hidden priority inversion because NNG's internal `taskq` threads started at prio 10!)
- **`nng_init()` called at `SCHED_FIFO` prio 25:** `p50 = 27.14 µs`, `p99 = 119.29 µs` (`34,191 msg/s` — QNX `PTHREAD_INHERIT_SCHED` elevates internal workers too!)

When finished, cleanly stop the VM to save laptop battery/thermals:

```bash
./qnx/stop_qemu.sh
```
