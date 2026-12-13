# Demo Video Script (< 2:30, No Music)

**Target length:** 2 minutes 15 seconds  
**Audio:** Clear voiceover or captions only (no copyrighted music).  
**Screen setup:** Terminal inside WSL2 Ubuntu (zoomed in so text is readable) + Browser tab showing the GitHub repo / Codelab page.

---

### Shot 1 (0:00 – 0:20) — Intro & Problem
- **On screen:** GitHub repo `JeedimetlaCharan704/nng-qnx` README & `patches/` folder.
- **Narration:** "Hi, I'm Charan. For the QNX Global Hackathon, I ported NNG (`nanomsg-next-gen`), a zero-dependency C messaging library, to QNX 8.0—all on a standard Windows laptop using QEMU with no external hardware."

### Shot 2 (0:20 – 0:45) — Boot & Prove QNX 8.0 Target
- **On screen:** Run `./qnx/launch_qemu.sh` (or show running QEMU) and `ssh -p 2222 root@127.0.0.1 "uname -a && pidin info"`.
- **Narration:** "Here is our live QNX 8.0.0 x86_64 virtual machine built with `mkqnximage` and running on KVM-accelerated QEMU with 1 GB RAM and 2 CPUs."

### Shot 3 (0:45 – 1:15) — Clean Cross-Compile with QNX `qcc`
- **On screen:** Run `./qnx/build.sh` showing upstream `nanomsg/nng` (`a19fd17`), applying our 5 QNX 8.0 patches, and compiling with `qcc 12.2.0` (`gcc_ntox86_64`).
- **Narration:** "Our reproducible build script applies 5 QNX 8.0 patches—fixing `libsocket` and `AF_INET6` CMake probes, stale Unix socket cleanup on `io-sock`, UDP address checks, `socketpair` peer credentials, and a 4 KiB `/dev/urandom` pool that cut microkernel IPC calls by 1024x."

### Shot 4 (1:15 – 1:45) — Running the Test Suite Inside QNX 8.0
- **On screen:** Run `./qnx/run_tests.sh` (or show live execution of `sockfd_test`, `ipc_test`, `udp_test`, `tcp_test` including `tcp6`, and `TEST_SUMMARY: pass=63 fail=0`).
- **Narration:** "All 63 test executables—including IPv6 TCP, IPC, WebSockets, socketpair, and C++ tests—deploy over SSH and pass on QNX 8.0."

### Shot 5 (1:45 – 2:15) — Real-Time `ClockCycles()` Benchmark & Codelab
- **On screen:** Show `nng_qnx_rt_bench` output inside QNX 8.0, highlighting `inproc_load_sched_rr` (`17,006 µs`) vs `inproc_load_fifo_app` (`4,146 µs`) vs `inproc_load_fifo_all` (`27.14 µs`), then switch briefly to the live GitHub Pages Codelab.
- **Narration:** "Finally, our QNX `ClockCycles()` benchmark proves how initializing `nng` inside a `SCHED_FIFO` priority-25 thread avoids hidden priority inversion—cutting median latency under CPU contention from 17 milliseconds down to 27 microseconds. The full source, logs, and beginner codelab are linked below. Thanks!"
