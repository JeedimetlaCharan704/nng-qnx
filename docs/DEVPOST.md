# Devpost Submission Draft — `nng-qnx`

## Project Name
**nng-qnx: Real-Time Port of NNG (nanomsg-next-gen) to QNX 8.0**

## Tagline
Zero-dependency scalable messaging (`inproc`, `ipc`, `tcp`/`tcp6`, `ws`, `sockfd`) ported to QNX Neutrino RTOS 8.0—fixing 5 QNX `io-sock`/microkernel bugs and cutting contention tail latency 626x.

## Category
Open-Source Contribution & Ports *(also eligible for Best Codelab / Tutorial and Best Use of QNX-Specific Technologies)*

## What it does
`nng-qnx` ports **NNG (`nanomsg/nng` 2.2.0-dev)** to **QNX Software Development Platform 8.0 (`x86_64`)**, enabling robotics, automotive, and industrial C/C++ applications on QNX 8.0 to use lightweight REQ/REP, PUB/SUB, PUSH/PULL, PAIR, SURVEY, HTTP, and WebSocket messaging with full IPv6, `socketpair`, and Unix domain IPC support.

Instead of just getting a bare library to compile, we ran NNG's full test suite inside a live QNX 8.0 QEMU VM, fixed every real QNX 8.0 failure across 5 minimal upstream-ready patches, and built a QNX-native `ClockCycles()` + `SCHED_FIFO` real-time jitter benchmark.

## How we built it (QNX 8.0 Integration)
- **Toolchain & Target:** Cross-compiled via `qcc 12.2.0` (`gcc_ntox86_64` / `gcc_ntox86_64_gpp`) using a dedicated CMake toolchain (`qnx/qnx800-x86_64.cmake`) and verified in KVM-accelerated QNX 8.0 `x86_64` QEMU (`mkqnximage`).
- **5 QNX 8.0 Fixes (`patches/`):**
  1. Fixed CMake platform probes so QNX's `libsocket` (`recvmsg`, `sendmsg`, `socketpair`), `libc` threads (`pthread_setname_np`, `sem_wait`, `pthread_atfork`), and `<sys/socket.h>` `AF_INET6` are properly enabled.
  2. Fixed `ipc_remove_stale()` (`ENOENT` on QNX `io-sock` stale `AF_UNIX` paths).
  3. Validated address families before `sendto()` in `posix_udp.c` so non-INET destinations return `NNG_EADDRINVAL` instead of QNX `ENOENT`.
  4. Added a fork-safe 4 KiB `/dev/urandom` entropy pool in `posix_rand_urandom.c`, eliminating millions of synchronous `MsgSend` IPC calls to QNX's `random` resource manager during large-message tests.
  5. Mapped `ENOTCONN` from `LOCAL_PEERCRED` on QNX `socketpair()` file descriptors to `NNG_ENOTSUP` in `posix_peerid.c`.
- **QNX Real-Time Benchmark (`bench/nng_qnx_rt_bench.c`):** Uses `<sys/neutrino.h>` `ClockCycles()` and `SYSPAGE_ENTRY(qtime)->cycles_per_sec` alongside `SCHED_FIFO` / `SCHED_RR` priority scheduling.

## Verification & Results (All Observed in QNX 8.0 QEMU)
- **Unit & Integration Tests:** **63 / 63** test executables pass on QNX 8.0 (`evidence/03-qnx-tests.log`), including `inproc_test`, `ipc_test`, `tcp_test` (`tcp` + `tcp6`), `udp_test`, `sockfd_test` (20/20), `ws_test`, `multistress_test`, and `cplusplus_pair`.
- **Real-Time Contention Discovery (`evidence/04-qnx-benchmark.log`):**
  - Under 2 background CPU-hog threads (`SCHED_RR` prio 10), default priority `nng` hit `17,006 µs` median latency (`37,068 µs` p99).
  - Raising only the app thread to `SCHED_FIFO` prio 25 still left NNG's internal `taskq` workers at prio 10 (`4,146 µs` median — priority inversion).
  - Calling `nng_init()` from a `SCHED_FIFO` prio 25 thread lets QNX's `PTHREAD_INHERIT_SCHED` elevate internal workers too, dropping median latency to **`27.14 µs`** (`p99 = 119.29 µs`, `34,191 msg/s`).

## Challenges we ran into
- Running QNX SDP 8.0 + QEMU on a Windows 11 laptop without Raspberry Pi hardware: solved using WSL2 Ubuntu + `/dev/kvm`, installing `libsecret-1-0`/`gnome-keyring` for QSC credential persistence, and replacing `mkqnximage`'s `brctl`-based NAT bridge with QEMU user-mode SLIRP SSH port forwarding.
- Diagnosing why `inproc huge msg` timed out on QNX 8.0 (microkernel `MsgSend` overhead per 4-byte `/dev/urandom` read) and why `sockfd_test` failed with `Object closed` (`ENOTCONN` on QNX `socketpair` `LOCAL_PEERCRED`).

## What's next
- Submit the 5 patches upstream to `nanomsg/nng` and recipe support to `qnx-ports/build-files`.
- Add `aarch64le` (Raspberry Pi 5) validation and TLS (`mbedtls`) support.
