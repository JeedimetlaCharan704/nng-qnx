#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK_DIR="${NNG_WORK_DIR:-$ROOT_DIR/.build-work}"
UPSTREAM_URL="https://github.com/nanomsg/nng.git"
UPSTREAM_COMMIT="a19fd17"
NNG_SRC="${WORK_DIR}/nng"
NNG_BUILD="${WORK_DIR}/build-nng-qnx"
BENCH_BUILD="${WORK_DIR}/build-bench-qnx"
STAGE_DIR="${WORK_DIR}/stage"
JOBS="${JOBS:-2}"

if [ -z "${QNX_HOST:-}" ] || [ -z "${QNX_TARGET:-}" ]; then
    if [ -f "${HOME}/qnx800/qnxsdp-env.sh" ]; then
        # shellcheck disable=SC1091
        source "${HOME}/qnx800/qnxsdp-env.sh"
    else
        echo "ERROR: QNX_HOST/QNX_TARGET not set. Source qnxsdp-env.sh first." >&2
        exit 1
    fi
fi

mkdir -p "${WORK_DIR}"

if [ ! -d "${NNG_SRC}/.git" ]; then
    echo "==> Cloning upstream nanomsg/nng..."
    git clone "${UPSTREAM_URL}" "${NNG_SRC}"
fi

echo "==> Checking out pinned upstream commit ${UPSTREAM_COMMIT} and applying QNX 8.0 patches..."
git -C "${NNG_SRC}" fetch --quiet origin || true
git -C "${NNG_SRC}" reset --hard "${UPSTREAM_COMMIT}"
git -C "${NNG_SRC}" clean -fd
git -C "${NNG_SRC}" checkout -B qnx-port "${UPSTREAM_COMMIT}"
git -C "${NNG_SRC}" am --3way "${ROOT_DIR}"/patches/*.patch

echo "==> Configuring NNG for QNX 8.0 (x86_64)..."
rm -rf "${NNG_BUILD}"
cmake -S "${NNG_SRC}" -B "${NNG_BUILD}" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="${ROOT_DIR}/qnx/qnx800-x86_64.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DNNG_TESTS=ON \
    -DNNG_ENABLE_TLS=OFF

echo "==> Building NNG (-j${JOBS})..."
cmake --build "${NNG_BUILD}" -j"${JOBS}"

echo "==> Building QNX Real-Time Benchmark..."
rm -rf "${BENCH_BUILD}"
cmake -S "${ROOT_DIR}/bench" -B "${BENCH_BUILD}" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="${ROOT_DIR}/qnx/qnx800-x86_64.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DNNG_INCLUDE_DIR="${NNG_SRC}/include" \
    -DNNG_LIBRARY="${NNG_BUILD}/libnng.so"
cmake --build "${BENCH_BUILD}" -j"${JOBS}"

echo "==> Staging stripped QNX binaries in ${STAGE_DIR}..."
rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}/lib" "${STAGE_DIR}/bin"
cp -a "${NNG_BUILD}"/libnng.so* "${STAGE_DIR}/lib/"
find "${NNG_BUILD}" -type f -executable \( -name "*_test" -o -name "cplusplus_pair" -o -name "*_lat" -o -name "*_thr" -o -name "pubdrop" \) -exec cp {} "${STAGE_DIR}/bin/" \;
cp "${BENCH_BUILD}/nng_qnx_rt_bench" "${STAGE_DIR}/bin/"
ntox86_64-strip "${STAGE_DIR}/bin/"* "${STAGE_DIR}/lib/"*.so.* 2>/dev/null || true

echo "==> Build complete. Staged $(ls -1 "${STAGE_DIR}/bin" | wc -l) QNX x86_64 binaries."
