# QNX 8.0 Porting Notes (`nanomsg/nng` @ `a19fd17`)

Upstream repository: `https://github.com/nanomsg/nng` (pinned commit `a19fd17`, NNG `2.2.0-dev`).

Although upstream `nng` contains a basic `CMAKE_SYSTEM_NAME MATCHES "QNX"` stanza, running its CMake configure and full test suite directly inside **QNX 8.0 (`x86_64` QEMU)** revealed **5 distinct QNX 8.0 platform bugs** plus **1 critical real-time scheduling insight**.

---

## Summary of Porting Fixes (`patches/`)

| # | Patch Commit | Root Cause on QNX 8.0 | Observed Unpatched Symptom | Fix |
|---|---|---|---|---|
| 1 | `90cf937` | `recvmsg`, `sendmsg`, and `socketpair` live in `libsocket` (`-lsocket`), `pthread_setname_np` / `sem_wait` / `pthread_atfork` live in `libc` (not `libpthread`), and `AF_INET6` is in `<sys/socket.h>` (not `<netinet/in.h>`). | `sockfd_test` skipped 17/17 tests (`socketpair` not found), IPv6 (`tcp6`) was disabled, `recvmsg`/`sendmsg` fell back to bounce buffers, thread naming disabled. | Probe `libsocket` first and push onto `CMAKE_REQUIRED_LIBRARIES`; check `libc` pthread functions when `CMAKE_HAVE_LIBC_PTHREAD` is set; include `sys/socket.h` in `AF_INET6` check; pass `-D__EXT_BSD -D_QNX_SOURCE` in `CMAKE_REQUIRED_DEFINITIONS`. |
| 2 | `efcd981` | On QNX `io-sock`, `connect()` on a stale `AF_UNIX` socket path whose server exited without unlinking returns `ENOENT` (not `ECONNREFUSED`) while the socket node remains on disk. | `ipc_test` failed `Test ipc listen cleanup stale`: `expected success, got Address in use (10)`. | In `ipc_remove_stale()` (`src/platform/posix/posix_ipclisten.c`), when `connect()` fails with `ENOENT`, verify `lstat(path, &st) == 0 && S_ISSOCK(st.st_mode)` and `unlink(path)`. |
| 3 | `8b4577c` | On QNX `io-sock`, calling `sendto()` on an `AF_INET` UDP socket with an `AF_UNIX` destination fails with `ENOENT` (`NNG_ESYSERR + 2`) rather than `EAFNOSUPPORT`. | `udp_test` failed `Test udp send ipc address` (`udp_test.c:386`). | Validate `dst != NULL && (dst->s_family == NNG_AF_INET \|\| dst->s_family == NNG_AF_INET6)` in `nni_posix_udp_dosend()` (`src/platform/posix/posix_udp.c`) and fail fast with `NNG_EADDRINVAL`. |
| 4 | `09e66dc` | QNX `libc` has no `arc4random_buf`/`getentropy`/`getrandom`, so `nng` uses `posix_rand_urandom.c`. Each `nni_random()` call issues a 4-byte `read()` IPC message (`MsgSend`) to the `/dev/urandom` resource manager. | `nuts_tran_huge_msg()` performs ~5.24M `nng_random()` calls, causing `inproc_test`, `tcp_test`, `ws_test`, and `multistress_test` to time out (>45s). | Buffer `/dev/urandom` reads into a 4 KiB (`1024 x uint32_t`) pool under `urandom_lock` with `getpid()` fork-safety tracking, cutting resource-manager IPC round-trips by 1024x. |
| 5 | `d707dd2` | QNX `io-sock` `socketpair(AF_UNIX, SOCK_STREAM, ...)` succeeds for data transfer, but `getsockopt(fd, SOL_LOCAL, LOCAL_PEERCRED, ...)` and `getpeereid(fd, ...)` return `errno = ENOTCONN` (257), which `nni_plat_errno()` mapped to `NNG_ECLOSED` (`Object closed`). | `sockfd_test` failed `Test socket pipe peer id`: `expected Not supported (9), got Object closed (7)`. | In `nni_posix_peerid()` (`src/platform/posix/posix_peerid.c`), map `ENOTCONN`, `ENOPROTOOPT`, and `EOPNOTSUPP` from `LOCAL_PEERCRED` to `NNG_ENOTSUP` instead of `NNG_ECLOSED`. |

---

## Bonus Real-Time Microkernel Finding: Avoiding NNG Priority Inversion on QNX

Using `bench/nng_qnx_rt_bench.c` (`ClockCycles()` at `2,496,218,798 Hz` + `SYSPAGE_ENTRY(qtime)->cycles_per_sec`) under 2 CPU-hog threads running at `SCHED_RR` priority 10 on our 2-vCPU QNX 8.0 QEMU VM:

1. **All default priority (`SCHED_RR` prio 10):** median latency jumps from `72.59 µs` (idle) to **`17,006.12 µs`** (`p99 = 37,067.96 µs`, `50.4 msg/s`).
2. **Naive `SCHED_FIFO` prio 25 on app threads only (after `nng_init()`):** median latency drops only to **`4,145.51 µs`** (`p99 = 8,994.53 µs`, `203.7 msg/s`) because `nng_init()` already spawned NNG's internal `taskq`/poller threads at priority 10 — creating a hidden priority inversion!
3. **`nng_init()` called while thread is `SCHED_FIFO` prio 25 (`PTHREAD_INHERIT_SCHED`):** NNG's internal worker threads inherit priority 25, dropping median latency to **`27.14 µs`** (`p99 = 119.29 µs`, `max = 404.34 µs`, `34,190.7 msg/s`) — **626x lower median latency** and **678x higher throughput** under 100% CPU contention.
