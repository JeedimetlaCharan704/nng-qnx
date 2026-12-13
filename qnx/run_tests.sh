#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK_DIR="${NNG_WORK_DIR:-$ROOT_DIR/.build-work}"
STAGE_DIR="${WORK_DIR}/stage"
SSH_PORT="${QNX_SSH_PORT:-2222}"
SSH_OPTS=(-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -p "${SSH_PORT}")

if [ ! -d "${STAGE_DIR}/bin" ]; then
    echo "ERROR: ${STAGE_DIR} not found. Run ./qnx/build.sh first." >&2
    exit 1
fi

echo "==> Deploying staged binaries to QNX QEMU (/data/nng_test)..."
tar -C "${STAGE_DIR}" -cf - . | ssh "${SSH_OPTS[@]}" root@127.0.0.1 "rm -rf /data/nng_test && mkdir -p /data/nng_test && tar -C /data/nng_test -xf -"

echo "==> Running full NNG test suite on QNX 8.0..."
ssh "${SSH_OPTS[@]}" root@127.0.0.1 '
export LD_LIBRARY_PATH=/data/nng_test/lib:$LD_LIBRARY_PATH
cd /data/nng_test/bin
pass=0
fail=0
fail_list=""
for t in *_test cplusplus_pair; do
  printf "=== RUN %s ===\n" "$t"
  if timeout -k 5 120 ./"$t" 2>&1; then
    echo "RESULT: PASS ($t)"
    pass=$((pass + 1))
  else
    rc=$?
    echo "RESULT: FAIL ($t) rc=$rc"
    fail=$((fail + 1))
    fail_list="$fail_list $t($rc)"
  fi
done
echo "TEST_SUMMARY: pass=$pass fail=$fail failed=[$fail_list]"
test "$fail" -eq 0
'

echo "==> Running QNX Real-Time NNG Benchmark..."
ssh "${SSH_OPTS[@]}" root@127.0.0.1 '
export LD_LIBRARY_PATH=/data/nng_test/lib:$LD_LIBRARY_PATH
/data/nng_test/bin/nng_qnx_rt_bench /tmp/bench.json
'
