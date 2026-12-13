# nng-qnx — NNG (nanomsg-next-gen) Ported to QNX SDP 8.0

A complete, reproducible **QNX Neutrino RTOS 8.0 (`x86_64`)** port, patch series, real-time scheduling benchmark, and beginner codelab for [**NNG (`nanomsg/nng`)**](https://github.com/nanomsg/nng) — built and verified end-to-end inside KVM-accelerated QEMU on a standard Windows 11 laptop with no physical Raspberry Pi or target board.

- **Upstream Project:** [`https://github.com/nanomsg/nng`](https://github.com/nanomsg/nng) (pinned commit `a19fd17`, NNG `2.2.0-dev`, MIT License)
- **Target OS:** QNX Neutrino RTOS `8.0.0` (`2026/10/30-09:10:05EDT x86pc x86_64`)
- **Toolchain:** QNX SDP 8.0 `qcc` / `q++` `12.2.0` (`gcc_ntox86_64` / `gcc_ntox86_64_gpp`), CMake, Ninja
- **Target Execution Environment:** `qemu-system-x86_64` (`1 GB` RAM, `2` vCPUs, `--enable-kvm --cpu host`, `mkqnximage`)
- **Live Codelab & Benchmark Site:** [`https://JeedimetlaCharan704.github.io/nng-qnx/`](https://JeedimetlaCharan704.github.io/nng-qnx/)
- **Demo Video (YouTube):** [`https://youtu.be/Rt_MYjbfRr8`](https://youtu.be/Rt_MYjbfRr8)

---

## Why This Matters

`nng` is a zero-dependency C messaging library (REQ/REP, PUB/SUB, PUSH/PULL, PAIR, SURVEY, HTTP, WebSocket over `inproc`, `ipc`, `tcp`/`tcp6`, and `socketpair`). Prior to this port, `qnx-ports` had no NNG recipe, and running upstream `nng` on QNX 8.0 silently disabled IPv6, `socketpair`, `recvmsg`/`sendmsg`, and thread naming, failed `ipc_test` and `udp_test`, and timed out on large-message tests due to microkernel `/dev/urandom` IPC overhead.

This repository provides **5 minimal, upstream-ready patches**, one-command build/QEMU/test scripts, **63/63 passing test binaries on QNX 8.0**, and a **real-time `ClockCycles()` benchmark** uncovering and solving NNG worker-thread priority inversion on QNX.

---

## Quick Start (Reproduce From a Clean Checkout)

### Prerequisites
- QNX SDP 8.0 installed (e.g. `~/qnx800`) with `source ~/qnx800/qnxsdp-env.sh`
- `cmake`, `ninja`, `git`, `qemu-system-x86_64`, `openssh-client`

### 1. Build NNG + QNX Real-Time Benchmark
```bash
source ~/qnx800/qnxsdp-env.sh
./qnx/build.sh
```

### 2. Boot QNX 8.0 in QEMU
```bash
./qnx/launch_qemu.sh
```

### 3. Deploy & Run All 63 Tests + Real-Time Benchmark Inside QNX 8.0
```bash
./qnx/run_tests.sh
```

### 4. Stop QEMU
```bash
./qnx/stop_qemu.sh
```

---

## Verification & Test Results

All tests were cross-compiled with `qcc 12.2.0` and executed directly inside **QNX 8.0.0 QEMU** (`evidence/03-qnx-tests.log`):

- **Result:** **63 / 63 test executables passed (`fail=0`)**, including:
  - Core & Platform: `aio_test`, `errors_test`, `files_test`, `id_test`, `idhash_test`, `init_test`, `list_test`, `lmq_test`, `log_test`, `message_test`, `msgqueue_test`, `platform_test`, `resolver_test`, `sock_test`, `sockaddr_test`, `stats_test`, `synch_test`, `url_test`
  - Transports: `inproc_test`, `ipc_test` (with stale `AF_UNIX` cleanup fixed), `tcp_test` (both IPv4 `tcp` and IPv6 `tcp6`), `udp_test`, `udp_tran_test`, `udp_wire_test`, `sockfd_test` (`20/20` subtests passing), `ws_test`
  - Protocols & Stress: `bus_test`, `pair0_test`, `pair1_test`, `pair1_poly_test`, `pull_test`, `push_test`, `pub_test`, `sub_test`, `xsub_test`, `req_test`, `rep_test`, `xreq_test`, `xrep_test`, `reqstress_test`, `respond_test`, `survey_test`, `xrespond_test`, `xsurvey_test`, `device_test`, `multistress_test`, `nonblock_test`, `pipe_test`, `reconnect_test`, `reconnect_stress_test`, `scalability_test`, `cplusplus_pair`
  - Supplemental HTTP/WebSocket: `http_client_test`, `http_server_test`, `websocket_test`, `wssfile_test`, `base64_test`, `sha1_test`

---

## Real-Time Benchmark Results (`ClockCycles()` on QNX 8.0 QEMU)

Measured inside QNX 8.0 QEMU (`SYSPAGE_ENTRY(qtime)->cycles_per_sec = 2,496,218,798 Hz`) using `bench/nng_qnx_rt_bench.c` (`evidence/04-qnx-benchmark.log` & `evidence/04-qnx-benchmark.json`).  
*Note: QEMU with KVM is a virtualized target, so absolute microsecond figures are indicative of QEMU x86_64 rather than bare-metal hardware; relative scheduling behavior under CPU load reflects QNX 8.0's real-time scheduler.*

| Scenario | Payload / Iters | Background Load | App / NNG Worker Priority | Min (µs) | p50 (µs) | p95 (µs) | p99 (µs) | Max (µs) | Throughput |
|---|---:|---|---|---:|---:|---:|---:|---:|---:|
| `inproc_idle` | 64 B / 5000 | None | Default (`10 RR` / `10 RR`) | 15.53 | 72.59 | 227.85 | 435.48 | 1,253.71 | 10,991 msg/s |
| `inproc_load_sched_rr` | 64 B / 1000 | 2 CPU hogs @ `10 RR` | `10 RR` / `10 RR` | 15,858.23 | 17,006.12 | 32,004.19 | 37,067.96 | 48,979.49 | 50 msg/s |
| `inproc_load_fifo_app` | 64 B / 1000 | 2 CPU hogs @ `10 RR` | `25 FIFO` / `10 RR` (inversion) | 3,874.93 | 4,145.51 | 8,049.64 | 8,994.53 | 15,936.41 | 204 msg/s |
| **`inproc_load_fifo_all`** | **64 B / 3000** | **2 CPU hogs @ `10 RR`** | **`25 FIFO` / `25 FIFO`** | **20.60** | **27.14** | **40.87** | **119.29** | **404.34** | **34,191 msg/s** |
| `ipc_unix_64b` | 64 B / 3000 | None | `20 FIFO` / `20 FIFO` | 80.91 | 332.82 | 765.88 | 1,094.30 | 5,620.04 | 2,597 msg/s |
| `tcp_loopback_64b` | 64 B / 3000 | None | `20 FIFO` / `20 FIFO` | 113.61 | 424.57 | 1,283.27 | 2,445.37 | 6,870.13 | 1,781 msg/s |

**Key takeaway:** Raising only application threads to `SCHED_FIFO` after `nng_init()` still suffers **4.15 ms** median latency under load because NNG's internal `taskq` threads run at priority 10. Calling `nng_init()` from a `SCHED_FIFO` priority-25 thread leverages QNX `PTHREAD_INHERIT_SCHED` so NNG's internal workers inherit priority 25—cutting median latency by **626x** (`17,006 µs → 27.14 µs`) under 100% CPU contention.

---

## Evidence of QNX 8.0 Use

| File | Purpose / QNX-Specific Tie-In |
|---|---|
| [`qnx/qnx800-x86_64.cmake`](qnx/qnx800-x86_64.cmake) | Sets `CMAKE_SYSTEM_NAME QNX`, `qcc`/`q++` `gcc_ntox86_64` compilers, `QNX_TARGET` sysroot |
| [`patches/0001-cmake-fix-QNX-8.0-libsocket-libc-pthread-and-AF_INET.patch`](patches/0001-cmake-fix-QNX-8.0-libsocket-libc-pthread-and-AF_INET.patch) | Enables `-D__EXT_BSD`, `-D_QNX_SOURCE`, `libsocket` (`recvmsg`/`sendmsg`/`socketpair`), `libc` pthreads, `<sys/socket.h>` `AF_INET6` |
| [`patches/0002-posix-ipc-unlink-stale-socket-files-when-connect-ret.patch`](patches/0002-posix-ipc-unlink-stale-socket-files-when-connect-ret.patch) | Handles QNX `io-sock` `ENOENT` on stale `AF_UNIX` sockets |
| [`patches/0003-posix-udp-validate-INET-INET6-destination-address-be.patch`](patches/0003-posix-udp-validate-INET-INET6-destination-address-be.patch) | Prevents QNX `sendto()` `ENOENT` on non-INET UDP destinations |
| [`patches/0004-posix-rand-buffer-dev-urandom-reads-for-microkernel-.patch`](patches/0004-posix-rand-buffer-dev-urandom-reads-for-microkernel-.patch) | Batches `/dev/urandom` reads (4 KiB pool) to cut microkernel `MsgSend` IPC overhead 1024x |
| [`patches/0005-posix-peerid-return-NNG_ENOTSUP-when-LOCAL_PEERCRED-.patch`](patches/0005-posix-peerid-return-NNG_ENOTSUP-when-LOCAL_PEERCRED-.patch) | Handles QNX `io-sock` `socketpair()` `LOCAL_PEERCRED` `ENOTCONN` cleanly |
| [`bench/nng_qnx_rt_bench.c`](bench/nng_qnx_rt_bench.c) | Uses `<sys/neutrino.h>` `ClockCycles()`, `<sys/syspage.h>` `cycles_per_sec`, `SCHED_FIFO` / `SCHED_RR` |
| [`evidence/`](evidence/) | Real unpatched & patched configure, build, 63/63 QNX test logs, `ClockCycles()` benchmark logs, and `uname -a` / `pidin info` |

---

## Documentation & Links
- **Beginner Codelab:** [`docs/CODELAB.md`](docs/CODELAB.md) (and live web guide at [`docs/index.html`](docs/index.html))
- **Porting Deep Dive:** [`docs/PORTING_NOTES.md`](docs/PORTING_NOTES.md)
- **Host/QEMU Setup Log:** [`docs/SETUP.md`](docs/SETUP.md)
- **Devpost Summary & Video Script:** [`docs/DEVPOST.md`](docs/DEVPOST.md), [`docs/VIDEO_SCRIPT.md`](docs/VIDEO_SCRIPT.md)

## License & Credits
- Porting layer, CMake toolchain, scripts, benchmark, and documentation: **MIT License** ([`LICENSE`](LICENSE)).
- Upstream NNG (`nanomsg/nng`): **MIT License**, Copyright Staysail Systems, Inc. and contributors ([`NOTICE`](NOTICE)).
